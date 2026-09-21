/* Freestanding MIPS-I code, installed by the native loader. */
typedef unsigned char u8;
typedef signed char s8;
typedef unsigned short u16;
typedef signed short s16;
typedef unsigned int u32;
typedef signed int s32;

enum {
    Enter, Exit, Actor, Die, Weapon, Item, AutoAim, Socom, Laser,
    Nikita, Throw, Choke, Motion, Yaw, MatrixEuler, Nothing, ProneBegin,
    IdleUpdate, CrouchUpdate, ProneIdleUpdate, RunUpdate, ProneMoveUpdate,
    BoxIdleUpdate, BoxMoveUpdate, ShootUpdate, RunGunUpdate, RunGunBeginUpdate, RunBeginUpdate,
    DuctExit,
    FunctionCount
};

struct API {
    u32 magic, version, actor_size, shift;
    u32 player_status, game_status, input_blocked, camera, snake_camera;
    u32 first_person;
    s32 move_dir_offset;
    u32 functions[FunctionCount];
};
__attribute__((section(".fp_api"))) volatile struct API fp_api;
static void *owner;

#define WORD(p, o) (*(u32 *)((u8 *)(p) + (o)))
#define HALF(p, o) (*(s16 *)((u8 *)(p) + (o)))
#define STATUS (*(u32 *)fp_api.player_status)
#define GAME_STATUS (*(u32 *)fp_api.game_status)
#define CAMERA (*(s16 *)fp_api.camera)
#define MODE (*(s16 *)fp_api.first_person)
#define FIELD(w, o) WORD(w, (o) - fp_api.shift)
#define SHORT(w, o) HALF(w, (o) - fp_api.shift)
#define CALL0(n, w) ((void (*)(void *))fp_api.functions[n])(w)
#define CALL1(n, w, t) ((void (*)(void *, int))fp_api.functions[n])(w, t)

enum { Owned = 1, Latched = 2, Aiming = 4, Reverse = 8, InLook = 16, Switching = 32 };
enum {
    Watch = 1, Intrude = 2, NormalWatch = 8, Moving = 16,
    StillWatch = 0x400, Attack = 0x800, MenuDisable = 0x8000,
    MoveWatch = 0x40000, PadOff = 0x20000000
};
enum { Triangle = 0x10, Up = 0x1000, Down = 0x4000, ForwardBack = Up | Down };

static u32 *state(void *w) { return (u32 *)((u8 *)w + fp_api.actor_size); }
static u16 *pad(void *w) { return (u16 *)FIELD(w, 0x9B0); }
static int integral(void) { return fp_api.shift == 0; }
static int latched(void *w)
{
    return integral() ? (WORD(w, 0x898) & 0x10) != 0 : (*state(w) & Latched) != 0;
}
static int aiming(void *w)
{
    return integral() ? (WORD(w, 0x898) & 0x20) != 0 : (*state(w) & Aiming) != 0;
}
static int eligible(void *w)
{
    return !(FIELD(w, 0x920) & 0x200) && !(FIELD(w, 0x9AC) & 2)
        && !(WORD(w, 0x894) & 4)
        && (!integral() || !(WORD(w, 0x898) & 0x100));
}
static void clear_look(void *w)
{
    *state(w) &= ~Aiming;
    if (integral()) WORD(w, 0x898) &= ~0x20u;
    STATUS &= ~(NormalWatch | StillWatch | MenuDisable);
    STATUS |= Watch;
    SHORT(w, 0xA56) = 0;
    WORD(w, 0x894) &= ~0x8000u;
}
static void leave(void *w)
{
    const int owned = (*state(w) & Owned) != 0;
    *state(w) = 0;
    CALL0(Exit, w);
    if (owned && integral()) MODE = 0;
}

void fp_exit(void *w)
{
    if (latched(w) && (*state(w) & (InLook | Switching)) && eligible(w)
        && !(STATUS & Intrude)) {
        if (*state(w) & InLook) clear_look(w);
        return;
    }
    leave(w);
}

void fp_duct_exit(void *w)
{
    const int active = latched(w);
    CALL0(DuctExit, w);
    if (active) {
        *state(w) &= ~(Latched | Aiming | Reverse);
        STATUS &= ~(Watch | NormalWatch | StillWatch | MoveWatch);
    }
}

void fp_input(void *w)
{
    u16 *p = pad(w);
    int mode, flags;
    owner = w;
    mode = integral() && MODE;
    if (p[3] & Triangle) {
        if (!latched(w)) {
            if (eligible(w) && !(GAME_STATUS & 0xD0000000u) && !(STATUS & (PadOff | Intrude))) {
                if (!mode) {
                    *state(w) |= Owned;
                    if (integral()) MODE = 1;
                }
                CALL0(Enter, w);
                *state(w) |= Latched;
                if (integral()) WORD(w, 0x898) |= 0x10;
                STATUS &= ~MenuDisable;
            }
        } else if (eligible(w) && !(STATUS & Intrude)) {
            leave(w);
        }
        return;
    }
    if (latched(w) && ((GAME_STATUS & 0x10000000u) || (STATUS & PadOff))) {
        if (eligible(w) && !(STATUS & Intrude)) leave(w);
        return;
    }
    if (!(p[1] & Triangle)) return;
    flags = Attack | (latched(w) ? 0 : Watch);
    if (*(u32 *)fp_api.input_blocked || (WORD(w, 0x894) & 4) || (STATUS & flags)
        || FIELD(w, 0x9CC) == fp_api.functions[Nothing] || (mode && !latched(w))) return;
    if (latched(w)) {
        *state(w) |= Aiming;
        if (integral()) WORD(w, 0x898) |= 0x20;
        STATUS |= Watch | NormalWatch | StillWatch | MenuDisable;
    } else {
        CALL0(Enter, w);
        STATUS |= NormalWatch;
    }
}

static s32 *move_dir(void)
{
    u32 gp;
    __asm__ volatile ("move %0, $gp" : "=r"(gp));
    return (s32 *)(gp + fp_api.move_dir_offset);
}

void fp_dispatch(void *w, int time)
{
    u32 fn, before;
    s32 previous, direction;
    int moving, adapt, reverse_prone, roll;
    u16 buttons;
    int look = latched(w) ? aiming(w) : (STATUS & Watch) != 0;
    fn = FIELD(w, look ? 0x9CC : 0x9C8);
    if (!latched(w) || look) {
        if (latched(w)) *state(w) |= InLook;
        ((void (*)(void *, int))fn)(w, time);
        *state(w) &= ~InLook;
        return;
    }
    buttons = pad(w)[0];
    moving = (buttons & ForwardBack) != 0;
    adapt = fn == fp_api.functions[IdleUpdate] || fn == fp_api.functions[CrouchUpdate]
        || fn == fp_api.functions[ProneIdleUpdate] || fn == fp_api.functions[RunUpdate]
        || fn == fp_api.functions[ProneMoveUpdate] || fn == fp_api.functions[BoxIdleUpdate]
        || fn == fp_api.functions[BoxMoveUpdate] || fn == fp_api.functions[ShootUpdate]
        || fn == fp_api.functions[RunGunUpdate] || fn == fp_api.functions[RunGunBeginUpdate];
    before = FIELD(w, 0x9B8);
    roll = HALF(w, 0x70);
    previous = *move_dir();
    direction = HALF(w, 0x6E) & 4095;
    reverse_prone = fn == fp_api.functions[ProneMoveUpdate] && (buttons & Down);
    if (adapt) {
        *move_dir() = moving ? (direction + (reverse_prone ? 2048 : 0)) & 4095 : -1;
        if (!moving && (fn == fp_api.functions[RunUpdate] || fn == fp_api.functions[RunGunUpdate]))
            SHORT(w, 0xA3A) = 4;
    }
    ((void (*)(void *, int))fn)(w, time);
    if (adapt) {
        *move_dir() = previous;
        if (FIELD(w, 0x9B8) == before) {
            if (fn == fp_api.functions[RunUpdate] || fn == fp_api.functions[RunGunUpdate])
                HALF(w, 0x70) = roll;
            CALL0(Yaw, w);
            if (fn == fp_api.functions[ProneMoveUpdate] || fn == fp_api.functions[ProneIdleUpdate])
                HALF(w, 0x6C) = SHORT(w, 0xA2A);
        } else if (fn == fp_api.functions[CrouchUpdate]
            && FIELD(w, 0x9B8) == fp_api.functions[ProneBegin] && (buttons & Down)) {
            HALF(w, 0x6E) += 2048;
        }
    }
    if ((buttons & Down) && (STATUS & Moving)
        && (fn == fp_api.functions[BoxIdleUpdate]
            || (FIELD(w, 0x9B8) == before
                && (fn == fp_api.functions[RunUpdate] || fn == fp_api.functions[RunGunUpdate]
                    || fn == fp_api.functions[RunGunBeginUpdate] || fn == fp_api.functions[RunBeginUpdate]
                    || fn == fp_api.functions[BoxMoveUpdate]))))
        *state(w) |= Reverse;
}

void fp_motion(void *body)
{
    void *w = (u8 *)body - 0x9C;
    CALL0(Motion, body);
    if (latched(w) && (*state(w) & Reverse)) {
        HALF(w, 0x64) = -HALF(w, 0x64);
        HALF(w, 0x68) = -HALF(w, 0x68);
        *state(w) &= ~Reverse;
    }
}

int fp_contact_count(void *w)
{
    return latched(w) ? 0 : *(s8 *)((u8 *)w + 0x78);
}

void fp_actor(void *w)
{
    owner = w;
    if (latched(w) && (GAME_STATUS & 0xC0000000u)) {
        if (!(STATUS & Intrude)) leave(w);
        else *state(w) &= ~(Latched | Aiming | Reverse);
    }
    STATUS &= ~MoveWatch;
    CALL0(Actor, w);
    if (latched(w) && !aiming(w)) STATUS |= MoveWatch;
}

void fp_die(void *w)
{
    const int owned = (*state(w) & Owned) != 0;
    *state(w) = 0;
    if (owner == w) owner = 0;
    CALL0(Die, w);
    if (owned && integral()) MODE = 0;
}

void fp_weapon(void *w, int callback)
{
    u32 watch = 0;
    const int active = latched(w);
    if (active) {
        *state(w) |= Switching;
        if (!aiming(w)) {
            watch = STATUS & Watch;
            STATUS &= ~Watch;
        }
    }
    CALL1(Weapon, w, callback);
    *state(w) &= ~Switching;
    if (active && (FIELD(w, 0x920) & 0x200)) {
        *state(w) &= ~(Latched | Aiming | Reverse);
        STATUS |= StillWatch;
    } else if (latched(w)) STATUS |= watch;
}

void fp_item(void *w, int callback)
{
    const int active = latched(w);
    if (active) *state(w) |= Switching;
    CALL1(Item, w, callback);
    *state(w) &= ~Switching;
    if (active && (FIELD(w, 0x9AC) & 2)) {
        *state(w) &= ~(Latched | Aiming | Reverse);
        STATUS |= StillWatch;
    }
}

void fp_auto_aim(void *w)
{
    CALL0(AutoAim, w);
    if (latched(w)) HALF((void *)fp_api.snake_camera, 0x28) = HALF(w, 0x728);
}

void fp_nikita(void *w, int time)
{
    if (latched(w) && time == 0 && *(s16 *)FIELD(w, 0x918) != 0) leave(w);
    CALL1(Nikita, w, time);
}

static void head_camera(void *w)
{
    s16 rotation[4];
    ((void (*)(void *, void *))fp_api.functions[MatrixEuler])(
        (u8 *)WORD(w, 0x9C) + 0x270, rotation);
    WORD((void *)fp_api.snake_camera, 0x28) = WORD(rotation, 0);
    WORD((void *)fp_api.snake_camera, 0x2C) = WORD(rotation, 4);
}
void fp_throw(void *w, int time)
{
    CALL1(Throw, w, time);
    if (latched(w) && !SHORT(w, 0xA38)) head_camera(w);
}
void fp_choke(void *w, int time)
{
    CALL1(Choke, w, time);
    if (latched(w)) head_camera(w);
}

static int player_socom(void *w)
{
    return owner && latched(owner) && WORD(w, 0x44) == (u32)owner + 0x20;
}
void fp_laser(void *w)
{
    int length, count, i, start;
    u8 *vertices;
    if (!player_socom(w) || !CAMERA) {
        CALL0(Laser, w);
        return;
    }
    length = WORD(w, 0x100);
    if (!length) length = 10240;
    length += 515;
    count = (length + 1023) / 1024;
    if (count > 10) count = 10;
    HALF((void *)WORD(w, 0x58), 0x2A) = count;
    vertices = (u8 *)w + 0x60;
    start = 300;
    for (i = 0; i < count; ++i) {
        HALF(vertices, i * 16 + 2) = start;
        start -= 1024;
        HALF(vertices, i * 16 + 10) = start;
    }
    HALF(vertices, count * 16 - 6) = 300 - length;
}
void fp_socom(void *w)
{
    u32 flags;
    CALL0(Socom, w);
    if (!player_socom(w)) return;
    flags = *(u32 *)WORD(w, 0x50);
    if (flags & 1) {
        WORD((void *)WORD(w, 0x58), 0x24) &= ~0x100u;
        WORD((void *)WORD(w, 0x10C), 0x24) &= ~0x100u;
        HALF(w, 0x112) = CAMERA ? 300 : -215;
    }
}
