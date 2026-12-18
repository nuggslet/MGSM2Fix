#pragma once

#include "ketchup_disc_view.h"
#include "ketchup_official_ram.h"
#include "ketchup_read_proof.h"
#include <chrono>
#include <memory>
#include <utility>

namespace Ketchup
{
    class DiscSession
    {
    public:
        struct Preparation
        {
            enum class Status
            {
                Building,
                Rejected
            };
            SectorBuilder builder;
            std::unique_ptr<DiscView> view;
            SectorReadProof proof;
            std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
            Status status = Status::Building;

            bool Rejected() const { return status == Status::Rejected; }
        };

        DiscSession(void *manager, std::string sourcePath) : manager(manager), sourcePath(std::move(sourcePath)) {}

        void Begin(std::string scope)
        {
            ClearOutput();
            ramScope = std::move(scope);
            preparation = std::make_unique<Preparation>();
        }

        Preparation *Pending() { return preparation.get(); }
        const Preparation *Pending() const { return preparation.get(); }

        void Reject()
        {
            if (preparation) {
                preparation->status = Preparation::Status::Rejected;
            }
        }

        void InvalidateBaseline()
        {
            baselineInvalidated = true;
            Reject();
        }

        void Abandon()
        {
            preparation.reset();
        }

        void Release()
        {
            ClearOutput();
            preparation.reset();
        }

        // The emulator is re-initializing and will set up its disc again. Drop
        // boot RAM and change checks, but keep CD buffers for the manager's lifetime.
        void Retire()
        {
            Reject();
            packagePrepared = false;
            baselineInvalidated = false;
            preparedHighp.reset();
            composedRam.clear();
        }

        void Publish(SectorPlan output, std::vector<Ketchup_RamPatch> ram, std::optional<bool> highp)
        {
            if (!preparation || preparation->Rejected()) {
                throw std::logic_error("Cannot publish a missing or rejected disc preparation");
            }
            plan = std::move(output);
            composedRam = std::move(ram);
            packagePrepared = !composedRam.empty();
            if (packagePrepared) {
                preparedHighp = highp;
            } else {
                preparedHighp.reset();
            }
            baselineInvalidated = false;
            view = std::move(preparation->view);
            proof = std::move(preparation->proof);
            preparation.reset();
        }

        void *const manager;
        const std::string sourcePath;
        SectorPlan plan;
        SectorBuffers buffers;
        SectorReadProof proof;
        std::unique_ptr<DiscView> view;
        DiscView::Buffers viewBuffers;
        bool sourceCheckUntouched = true;
        bool inventoryExported = false;
        bool packagePrepared = false;
        bool baselineInvalidated = false;
        std::optional<bool> preparedHighp;
        std::string ramScope;
        std::optional<BootRamMapping> bootRam;
        std::vector<Ketchup_RamPatch> composedRam;

    private:
        std::unique_ptr<Preparation> preparation;

        void ClearOutput()
        {
            plan = {};
            proof = {};
            packagePrepared = false;
            baselineInvalidated = false;
            preparedHighp.reset();
            composedRam.clear();
            bootRam.reset();
            view.reset();
        }
    };
} // namespace Ketchup
