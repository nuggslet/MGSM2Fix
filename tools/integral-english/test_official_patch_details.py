"""Game-data-free regressions for the player-facing patch analysis."""
import csv
import json
import struct
import unittest

from verify_official_patch_details import (
    BUTTONS, DOCS, Unit, analyse, fragment_contexts, item_changes, read_disc, read_snapshot,
    serialize, text_facts, units, validate,
)


class TextChanges(unittest.TestCase):
    def test_font_indices_not_shift_jis(self):
        self.assertEqual(units(b"A\x81\x80\xC1\x80\x80\x00"),
                         [Unit("text", "A"), Unit("glyph", "8180"),
                          Unit("glyph", "8180"), Unit("padding", "")])

    def test_western_controller_bank(self):
        result = text_facts(b"\x90\x1B", b"\x80\x80")
        self.assertEqual(result["removed_glyphs"], {"901B": 1})
        self.assertEqual(result["added_glyphs"], {"8080": 1})

    def test_button_words_and_spacers(self):
        result = text_facts(b"Select Button", b"\x81\x90" + b"\x80\x00" * 5 + b" ")
        self.assertEqual(result["removed_words"], {"Button": 1, "Select": 1})
        self.assertEqual(result["added_glyphs"], {"8190": 1})
        self.assertEqual(result["new_layout"]["encoded_spacers"], 5)
        self.assertEqual(result["new_layout"]["spaces"], 1)

    def test_line_breaks_are_not_words(self):
        result = text_facts(b"A\x80#\x80NB\x80|C\rD", b"A B C D")
        self.assertEqual(result["old_layout"]["line_breaks"], 3)
        self.assertFalse(result["removed_words"])
        self.assertFalse(result["added_words"])

    def test_accents_are_not_controls_or_guessed_unicode(self):
        self.assertEqual(units(b"M\x1f\x0fdicament")[:2],
                         [Unit("text", "M"), Unit("accent", "<1F:0F>")])
        self.assertIn("M<1F:0F>dicament", text_facts(b"M\x1f\x0fdicament", b"")["removed_words"])

    def test_partial_units_are_explicit(self):
        self.assertEqual(units(b"A\x81")[-1], Unit("partial", "81"))
        self.assertEqual(text_facts(b"A\x81", b"")["old_layout"]["partial_units"], ["81"])

    def test_codec_format_variants_are_not_start_or_l2(self):
        for code in ("8086", "8186", "8089", "8189"):
            self.assertIn("SELECT / Codec", BUTTONS[code])
            self.assertNotIn("START", BUTTONS[code])
            self.assertNotIn("L2", BUTTONS[code])

    def test_unchanged_variants(self):
        result = text_facts(b"PUSH SELECT\0callback type", b"PUSH SELECT\0callback type")
        self.assertFalse(result["removed_words"] or result["added_words"])
        self.assertEqual(result["old_layout"], result["new_layout"])

    def test_gcl_length_bytes_are_not_words(self):
        def frame(text):
            return bytes([7, len(text) + 1]) + text + b"\0"
        left = b"alpha " + b"x" * 40
        result = text_facts(frame(left + b" word") + frame(b"more"),
                            frame(left) + frame(b"word more"), gcl=True)
        self.assertFalse(result["removed_words"] or result["added_words"])
        self.assertNotEqual(result["old_layout"]["gcl_strings"], result["new_layout"]["gcl_strings"])

    def test_no_claimed_text_at_wrong_target(self):
        result = analyse({"bucket": "controls.codec-dialogue",
                          "observations": '[{"issues":["wrong-target"]}]'},
                         b"\x90\x1B", b"\x81\x80")
        self.assertNotIn("text", result)
        self.assertIn("withheld", result["text_analysis"])

    def test_bitmap_names(self):
        result = analyse({"bucket": "controls.font-glyphs", "file": "font_menu.bin", "observations": "[]"},
                         bytes(36), bytes([1]) * 36)
        self.assertEqual(result["bitmap"], "Menu: three horizontal bars")


class ItemChanges(unittest.TestCase):
    @staticmethod
    def entry(name, body):
        return b"\xB0\x14" + name + b"\xD0\x15" + body + b"\0\0"

    def test_only_changed_heading_slots(self):
        unchanged = self.entry(b"Card", b"Opens a door.")
        before = unchanged + self.entry(b"Rations", b"Press \x90\x1B.")
        after = unchanged + self.entry(b"Rations", b"Press \x81\x80.")
        result = item_changes(before, after)
        self.assertEqual(len(result), 1)
        self.assertEqual((result[0]["slot"], result[0]["heading"]), (1, "Rations"))

    def test_encoded_nul_is_not_record_delimiter(self):
        before = self.entry(b"Camera", b"Press R1.")
        after = self.entry(b"Camera", b"Press \x81\x85\x80\x00.")
        result = item_changes(before, after)
        self.assertEqual(len(result), 1)
        self.assertEqual(result[0]["changes"]["new_layout"]["encoded_spacers"], 1)

    def test_changed_heading_is_not_silently_remapped(self):
        with self.assertRaisesRegex(ValueError, "identity"):
            item_changes(self.entry(b"Card", b"Use."), self.entry(b"Wrong", b"Use."))

    def test_missing_heading_is_error(self):
        with self.assertRaisesRegex(ValueError, "count"):
            item_changes(b"not an item table", b"not an item table")


class SourceSemantics(unittest.TestCase):
    def test_raw_write_can_enter_trailer(self):
        import io
        raw = bytes(range(256)) * 30
        image = {"offset": 7}
        self.assertEqual(read_disc(io.BytesIO(raw), image, 2068, 12), raw[2075:2087])

    def test_large_write_skips_sector_metadata(self):
        import io
        raw = b"H" * 24 + b"A" * 2048 + b"T" * 280 + b"H" * 24 + b"B" * 2048 + b"T" * 280
        self.assertEqual(read_disc(io.BytesIO(raw), {"offset": 0}, 24, 2049), b"A" * 2048 + b"B")

    def test_truncated_source_is_error(self):
        import io
        with self.assertRaisesRegex(ValueError, "Truncated"):
            read_disc(io.BytesIO(b"H" * 24 + b"A" * 2048), {"offset": 0}, 24, 2049)

    def test_uncompressed_snapshot(self):
        def member(name, payload):
            encoded = name.encode("ascii")
            return b"lz4a" + struct.pack("<II", len(payload), len(payload)) + bytes([len(encoded)]) + encoded + payload
        ram = bytes(0x200000)
        self.assertEqual(read_snapshot(member("arch", b"psx") + member("ram.le32.bin", ram)), ram)

    def test_bad_snapshot_is_error(self):
        with self.assertRaisesRegex(ValueError, "header"):
            read_snapshot(b"bad")

    def test_adjacent_fragments_recover_complete_word(self):
        source = []
        for identity, offset, before, after in (("a", 10, b"MEMO", b"STOR"), ("b", 14, b"RY  ", b"AGE ")):
            row = {"id": identity, "kind": "ram", "offset": str(offset), "bucket": "storage.labels",
                   "file": "", "observations": "[]"}
            source.append((row, after, [{"image": "disc1", "before": before}]))
        result = fragment_contexts(source)
        self.assertEqual(result["a", "disc1"][0]["text"]["added_words"], {"STORAGE": 1})
        self.assertEqual(result["a", "disc1"][0]["ids"], ["a", "b"])

    def test_fragments_do_not_join_other_images_or_gaps(self):
        source = []
        for identity, offset, image in (("a", 10, "disc1"), ("b", 14, "disc2"), ("c", 18, "disc1")):
            row = {"id": identity, "kind": "ram", "offset": str(offset), "bucket": "storage.labels",
                   "file": "", "observations": "[]"}
            source.append((row, b"STOR", [{"image": image, "before": b"MEMO"}]))
        self.assertFalse(fragment_contexts(source))


class PublishedCatalogue(unittest.TestCase):
    @staticmethod
    def details():
        with (DOCS / "MGS1-official-patch-details.csv").open(newline="", encoding="ascii") as handle:
            return list(csv.DictReader(handle))

    def test_complete_mapping_and_original_selector_counts(self):
        with (DOCS / "MGS1-official-patches.csv").open(newline="", encoding="utf-8") as handle:
            base = list(csv.DictReader(handle))
        with (DOCS / "MGS1-official-patch-details.csv").open(newline="", encoding="ascii") as handle:
            details = list(csv.DictReader(handle))
        manifest = json.loads((DOCS / "MGS1-official-patch-details.json").read_text())
        original = json.loads((DOCS / "MGS1-official-patches.json").read_text())
        validate(details, manifest, base, original)
        self.assertEqual(manifest["settings"], {"ControllerIcons": 2732, "StorageText": 1415,
                         "DiscPromptText": 82, "Achievements": 89, "CutsceneEffects": 85,
                         "BitmapWidths": 8, "ControllerFontIcons": 58})
        self.assertEqual(serialize(details), (DOCS / manifest["catalogue"]).read_bytes())

    def test_real_codec_ui_payloads_are_all_unchanged(self):
        rows = [row for row in self.details() if row["bucket"] == "controls.codec-ui"]
        self.assertEqual(len(rows), 16)
        self.assertTrue(all(change["status"] == "unchanged"
                            for row in rows for change in json.loads(row["changes"])))

    def test_real_french_wrapping_is_not_a_word_change(self):
        rows = [row for row in self.details() if row["bucket"] == "text.french-line-wrap"]
        self.assertEqual(len(rows), 2)
        for row in rows:
            text = json.loads(row["changes"])[0]["text"]
            self.assertFalse(text["removed_words"] or text["added_words"]
                             or text["removed_glyphs"] or text["added_glyphs"])
            self.assertEqual([frame["bytes"] for frame in text["old_layout"]["gcl_strings"]], [51, 38])
            self.assertEqual([frame["bytes"] for frame in text["new_layout"]["gcl_strings"]], [48, 41])

    def test_real_item_tables_are_not_preview_truncated(self):
        rows = {row["id"]: row for row in self.details()}
        for identity, count in (("981:default:0001", 14), ("099:INTEGRAL:0001", 18),
                                ("101:default:0001", 70), ("102:default:0001", 70)):
            self.assertEqual(len(json.loads(rows[identity]["changes"])[0]["items"]), count)

    def test_font_artwork_retains_wrong_targets_and_unknown_preimages(self):
        rows = [row for row in self.details() if row["bucket"] == "controls.font-glyphs"]
        changes = [change for row in rows for change in json.loads(row["changes"])]
        self.assertEqual(len(changes), 64)
        self.assertEqual(sum(not change["bitmap_applies_to_font"] for change in changes), 6)
        self.assertEqual(sum(change["original_bitmap_identity"] == "Original font artwork identity unverified"
                             for change in changes), 21)
        self.assertEqual(sum(row["setting"] == "ControllerFontIcons" for row in rows), 58)
        self.assertTrue(all(not row["setting"] for row in rows if row["issues"]))


if __name__ == "__main__":
    unittest.main()
