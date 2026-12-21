#include "syringe_abi.h"
#include <initializer_list>

// Layout for the fingerprinted game/Phobos pair used by this project.
namespace {
using Plane = BYTE*;
constexpr DWORD aircraftVtable = 0x7e22a4;
constexpr int attackMission = 1, areaGuardMission = 11;
constexpr DWORD rangeMode = 3, airThreat = 4;
constexpr DWORD surfaceThreats = 0x08 | 0x10 | 0x20; // infantry, vehicles (including ships), buildings
constexpr int airSlot = 2;
constexpr BYTE ready = 0xa6, lastAir = 1, returning = 8, modeBits = lastAir | returning, rebind = 0x50;
// Three alignment bytes in the 0x6d8-byte AircraftClass image saved by the game.
constexpr unsigned airCapacity = 0x6cb, airRemaining = 0x6d6, stateTag = 0x6d7;
constexpr unsigned ammo = 0x2fc, planeType = 0x6c4, typeCapacity = 0x684;
constexpr unsigned pendingDebit = 0x6c8, currentTarget = 0x2b4, mission = 0xac;
constexpr unsigned attackFlightLock = 0x6d2;
constexpr unsigned regularWeapons = 0x898, eliteWeapons = 0xa94, weaponSize = 28;

template<class T> T& at(Plane p, unsigned n) { return *reinterpret_cast<T*>(p + n); }
Plane ptr(DWORD p) { return reinterpret_cast<Plane>(p); }
Plane gameAddress(DWORD preferred) { return moGameBase() + (preferred - 0x400000); }
bool isAircraft(Plane p) { return p && at<Plane>(p, 0) == gameAddress(aircraftVtable); }
bool guardingArea(Plane p) {
    return isAircraft(p) && at<int>(p, mission) == areaGuardMission;
}
bool enabled(Plane p) {
    return isAircraft(p) && (p[stateTag] & ~modeBits) == ready && p[airCapacity];
}
bool airborne(Plane target) {
    if (!target || !(at<DWORD>(target, 0x14) & 1)) return false;
    using IsInAir = bool (__thiscall*)(Plane);
    return at<IsInAir>(at<Plane>(target, 0), 0x54)(target);
}
int limit(int n, int lo, int hi) { return n < lo ? lo : n > hi ? hi : n; }

Plane weaponNamed(const char* name) {
    if (!name || !*name) return nullptr;
    // WeaponTypeClass::Array, populated by [WeaponTypes] before aircraft production.
    Plane registry = gameAddress(0x887568);
    auto items = at<Plane*>(registry, 4);
    for (int i = 0; i < at<int>(registry, 0x10); ++i)
        if (items[i] && lstrcmpiA(reinterpret_cast<char*>(items[i] + 0x24), name) == 0)
            return items[i];
    return nullptr;
}

Plane configuredWeapon(Plane rules, Plane type, const char* key, const char* fallback) {
    char name[64] = {};
    using ReadString = int (__thiscall*)(Plane, const char*, const char*, const char*, char*, int);
    auto readString = reinterpret_cast<ReadString>(gameAddress(0x528a10));
    if (readString(rules, reinterpret_cast<char*>(type + 0x24), key, "", name, sizeof(name)) > 0)
        if (Plane weapon = weaponNamed(name)) return weapon;
    return weaponNamed(fallback);
}

void initialize(Plane p, bool wasSaved) {
    const int oldAir = p[airRemaining];
    const BYTE previousMode = wasSaved ? p[stateTag] & modeBits : 0;
    p[stateTag] = ready | previousMode;
    p[airCapacity] = p[airRemaining] = 0;
    Plane type = at<Plane>(p, planeType);
    Plane rules = at<Plane>(gameAddress(0x887048), 0);
    if (!type || !rules) return;
    using ReadInt = int (__thiscall*)(Plane, const char*, const char*, int);
    int cap = reinterpret_cast<ReadInt>(gameAddress(0x5276d0))(rules, reinterpret_cast<char*>(type + 0x24), "AirCombat.Ammo", 0);
    if (cap <= 0 || cap > 255 || cap >= at<int>(type, typeCapacity)) return;
    Plane regular = configuredWeapon(rules, type, "AirCombat.Weapon", "JetInterceptMissile");
    if (!regular) return;
    Plane elite = configuredWeapon(rules, type, "AirCombat.EliteWeapon", nullptr);
    if (!elite) elite = regular;
    // The seven selected aircraft reserve index 2; indices 0/1 keep their native selection.
    for (unsigned base : {regularWeapons, eliteWeapons}) {
        Plane primary = type + base;
        Plane slot = primary + airSlot * weaponSize;
        for (unsigned n = 4; n < weaponSize; ++n) slot[n] = primary[n];
        at<Plane>(slot, 0) = base == regularWeapons ? regular : elite;
    }
    p[airCapacity] = static_cast<BYTE>(cap);
    p[airRemaining] = static_cast<BYTE>(wasSaved ? limit(oldAir, 0, cap) : cap);
}

struct Stocks { int ground, air; };
Stocks stocksAtTotal(Plane p, int rawTotal) {
    const int totalCap = at<int>(at<Plane>(p, planeType), typeCapacity);
    const int total = limit(rawTotal, 0, totalCap);
    const int maxAir = p[airCapacity];
    // Normalize saved counts against the total and both magazine capacities.
    const int minAir = limit(total - (totalCap - maxAir), 0, maxAir);
    const int air = limit(p[airRemaining], minAir, limit(total, 0, maxAir));
    return {total - air, air};
}
Stocks stocks(Plane p) { return stocksAtTotal(p, at<int>(p, ammo)); }
void storeStocks(Plane p, Stocks s) {
    p[airRemaining] = static_cast<BYTE>(s.air);
    at<int>(p, ammo) = s.ground + s.air;
}
void restock(Plane p, int before, int amount) {
    Stocks s = stocksAtTotal(p, before);
    const int groundCap = at<int>(at<Plane>(p, planeType), typeCapacity) - p[airCapacity];
    s.ground += limit(amount, 0, groundCap - s.ground);
    s.air += limit(amount, 0, p[airCapacity] - s.air);
    storeStocks(p, s);
}
void settlePending(Plane p, Stocks& s) {
    if (!p[pendingDebit]) return;
    int& stock = (p[stateTag] & lastAir) ? s.air : s.ground;
    if (stock > 0) --stock;
    p[pendingDebit] = 0;
}

struct MissionView { Plane plane; bool air; int openingStock, otherStock; };
MissionView view{};
int available(Plane p, bool air) {
    if (view.plane == p) return view.air == air ? at<int>(p, ammo) : 0;
    Stocks s = stocks(p);
    int n = air ? s.air : s.ground;
    if (p[pendingDebit] && bool(p[stateTag] & lastAir) == air && n > 0) --n;
    return n;
}
Stocks displayStocks(Plane p) {
    Stocks s;
    if (view.plane == p) {
        const int current = at<int>(p, ammo);
        s = view.air ? Stocks{view.otherStock, current} : Stocks{current, view.otherStock};
    } else {
        s = stocks(p);
    }
    int& pending = (p[stateTag] & lastAir) ? s.air : s.ground;
    if (p[pendingDebit] && pending > 0) --pending;
    return s;
}
void returnForService(Plane p) {
    // Called with the depleted mission's stock exposed to EnterIdleMode. Otherwise its
    // airport search can choose another Attack because the opposite magazine is loaded.
    p[stateTag] |= returning;
    // Fighter Delay1B locks the firing pass. We can exhaust the AA magazine
    // immediately after that callback, before native Attack reaches its normal
    // unlock at 0x418bec. A queued Enter cannot commence with this flag set.
    if (at<int>(p, mission) == attackMission) p[attackFlightLock] = 0;
    Plane table = at<Plane>(p, 0);
    using ClearMegaMission = void (__thiscall*)(Plane);
    at<ClearMegaMission>(table, 0x4a8)(p);
    using SetTarget = void (__thiscall*)(Plane, Plane);
    at<SetTarget>(table, 0x3c8)(p, nullptr);
    int& queued = at<int>(p, 0xb4);
    if (queued == 7) return; // a pad has already accepted this aircraft
    if (queued == attackMission || queued == 2 || queued == areaGuardMission || queued == 28) queued = -1;
    if (at<int>(p, mission) == 7 && at<Plane>(p, 0x5a4)) return;
    at<Plane>(p, 0x218) = nullptr; // release the patrol point when starting a new return
    using EnterIdle = bool (__thiscall*)(Plane, bool, bool);
    at<EnterIdle>(table, 0x484)(p, false, true);
}
void startService(Plane p, Stocks s) {
    at<int>(p, ammo) = 0;
    returnForService(p);
    storeStocks(p, s);
}
}

CALLBACK_EXPORT DWORD __cdecl JetCreated(Registers* r) {
    if (moSupportedBuild()) initialize(ptr(r->esi), false);
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetLoaded(Registers* r) {
    if (moSupportedBuild()) {
        Plane p = ptr(r->esi);
        // Type pointers are still being remapped during Load. Bind on the first simulation tick.
        p[stateTag] = (p[stateTag] & ~modeBits) == ready ? rebind | (p[stateTag] & modeBits) : 0;
    }
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetTick(Registers* r) {
    if (!moSupportedBuild()) return 0;
    Plane p = ptr(r->esi);
    if ((p[stateTag] & ~modeBits) != ready) initialize(p, (p[stateTag] & ~modeBits) == rebind);
    if (enabled(p) && !view.plane && at<int>(p, ammo) == at<int>(at<Plane>(p, planeType), typeCapacity)) {
        p[stateTag] &= ~returning;
    }
    if (enabled(p) && !view.plane && p[pendingDebit] && at<int>(p, mission) != attackMission) {
        Stocks s = stocks(p);
        settlePending(p, s);
        storeStocks(p, s);
    }
    // The mission dispatcher may not run again before a plane flies off-map.
    // Check for empty AA even without a target. A fresh ground order can
    // clear the service flag in JetAttack.
    if (enabled(p) && !view.plane && !(p[stateTag] & returning)) {
        Stocks s = stocks(p);
        if (!s.air) {
            int m = at<int>(p, mission);
            Plane target = at<Plane>(p, currentTarget);
            // Attack, area guard, and waypoint-move missions can all continue
            // toward an old route when the target hook is no longer called.
            if ((m == areaGuardMission || m == 2 || m == attackMission) && (!target || airborne(target))) {
                if (p[pendingDebit]) settlePending(p, s);
                startService(p, s);
            }
        }
    }
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetDockReload(Registers* r) {
    Plane p = ptr(r->esi);
    if (moSupportedBuild() && enabled(p)) {
        // The radio handler has accepted one service pulse. The displaced
        // instruction will commit EDI; EAX still contains the radio reply.
        restock(p, at<int>(p, ammo), 1);
        r->edi = at<int>(p, ammo);
    }
    return 0;
}

CALLBACK_EXPORT DWORD __cdecl JetReload(Registers* r) {
    Plane p = ptr(r->esi);
    if (moSupportedBuild() && enabled(p)) {
        // Native INC EDI ran before Ares applied ReloadAmount to the old total.
        // Preserve zero or negative Ares adjustments and its original notification.
        const int before = static_cast<int>(r->edi) - 1;
        const int after = at<int>(p, ammo);
        if (after > before) restock(p, before, after - before);
    }
    return 0;
}

CALLBACK_EXPORT DWORD __cdecl JetDrawAmmo(Registers* r) {
    Plane p = ptr(r->ebp);
    if (!moSupportedBuild() || !enabled(p)) return 0;
    Plane frame = ptr(r->esp);
    const int budget = at<int>(frame, 0x14); // native maximum pip count
    const int dx = at<int>(frame, 0x58), dy = static_cast<int>(r->esi);
    POINT delta;
    if (!moAmmoPipOffset(p, delta)) return 0;
    Plane shape = at<Plane>(gameAddress(0xac1480), 0); // PIPS2.SHP
    Plane surface = at<Plane>(gameAddress(0x887314), 0);
    Plane palette = at<Plane>(gameAddress(0x87f6c4), 0);
    if (!shape || !surface || !palette) return 0;
    POINT pos{at<int>(frame, 0x50) + delta.x,
              at<int>(frame, 0x54) + delta.y};
    using DrawShape = void (__fastcall*)(Plane, Plane, Plane, int, POINT*, Plane,
                                         int, int, int, int, int, int, int, int, int, int);
    auto draw = reinterpret_cast<DrawShape>(gameAddress(0x4aed70));
    auto magazine = [&](int capacity, int remaining, int fullFrame) {
        const int cells = limit(budget, 0, capacity);
        const int filled = remaining && cells
            ? 1 + static_cast<int>((static_cast<double>(remaining) * cells - 1) / capacity) : 0;
        for (int i = 0; i < cells; ++i) {
            draw(surface, palette, shape, i < filled ? fullFrame : 14, &pos, at<Plane>(frame, 0x80),
                 0x600, 0, 0, 0, 1000, 0, 0, 0, 0, 0);
            pos.x += dx;
            pos.y += dy;
        }
    };
    const Stocks s = displayStocks(p);
    const int airCap = p[airCapacity];
    magazine(at<int>(at<Plane>(p, planeType), typeCapacity) - airCap, s.ground, 13);
    pos.x += dx; // leave a full pip between the two fixed groups
    pos.y += dy;
    magazine(airCap, s.air, 16);
    return 0x70a4ec;
}
CALLBACK_EXPORT DWORD __cdecl JetAttack(Registers* r) {
    Plane p = ptr(r->edi);
    if (!moSupportedBuild() || !enabled(p)) return 0;
    Plane target = at<Plane>(p, currentTarget);
    const bool previousAir = (p[stateTag] & lastAir) != 0;
    const bool air = target ? airborne(target) : previousAir;
    Stocks s = stocks(p);
    if (air != previousAir) {
        settlePending(p, s);
        at<int>(p, 0xbc) = 0; // invalidate the previous strafing run
    }
    p[stateTag] = (p[stateTag] & ~lastAir) | (air ? lastAir : 0);
    int& selected = air ? s.air : s.ground;
    if (selected) {
        if (target) p[stateTag] &= ~returning;
        at<int>(p, ammo) = selected;
        MissionView outer = view;
        view = {p, air, selected, air ? s.ground : s.air};
        using Run = int (__thiscall*)(Plane);
        r->eax = at<Run>(at<Plane>(p, 0), 0x210)(p);
        view = outer;
        selected = limit(at<int>(p, ammo), 0, selected);
        // Ground strafing keeps the native once-per-pass debit.
        if (air) settlePending(p, s);
    }
    if (selected) {
        storeStocks(p, s);
    } else {
        startService(p, s);
        r->eax = 1;
    }
    return r->origin + 6;
}

CALLBACK_EXPORT DWORD __cdecl JetPatrol(Registers* r) {
    Plane p = ptr(r->edi);
    if (!moSupportedBuild() || !enabled(p)) return 0;

    // Phobos scans and queues Attack here. Only that later mission fires.
    // Keep the total visible while evaluating both classes of candidate.
    Stocks s = stocks(p);
    settlePending(p, s);
    if ((!s.ground && !s.air) || (p[stateTag] & returning)) {
        startService(p, s);
        r->eax = 1;
        return r->origin + 6;
    }
    storeStocks(p, s);
    Plane target = at<Plane>(p, currentTarget);
    if (target && !available(p, airborne(target))) {
        // The native scan reuses its current target before looking for another.
        using SetTarget = void (__thiscall*)(Plane, Plane);
        at<SetTarget>(at<Plane>(p, 0), 0x3c8)(p, nullptr);
    }
    return 0; // replay the original Mission_AreaGuard call
}

CALLBACK_EXPORT DWORD __cdecl JetLaserOrigin(Registers* r) {
    Plane p = ptr(r->esi);
    if (!view.plane || view.plane != p || !view.air) return 0;
    Plane frame = ptr(r->esp);
    if (at<int>(frame, 0x50) != airSlot) return 0;
    Plane type = at<Plane>(p, planeType);
    if (lstrcmpiA(reinterpret_cast<const char*>(type + 0x24), "STORM") == 0) {
        // LaserZap has resolved its source. Use the same world XYZ returned by
        // AircraftClass::GetCoords, before the native code resolves the target.
        struct WorldCoords { int x, y, z; };
        at<WorldCoords>(frame, 0x30) = at<WorldCoords>(p, 0x9c);
    }
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetFollowupShot(Registers* r) {
    // Phobos' second non-strafing volley doesn't set the deferred debit used by the first.
    // Hook 0x4186E2, after the Ares 0x4186D7 and Phobos 0x4186DD follow-up hooks.
    // Preserve any debit already made by the weapon, including for a multi-projectile Burst.
    Plane p = ptr(r->esi);
    if (view.plane == p && view.air && at<int>(p, ammo) == view.openingStock)
        p[pendingDebit] = 1;
    return 0;
}

CALLBACK_EXPORT DWORD __cdecl JetSelect(Registers* r) {
    // Both native selection branches have the same saved registers and target argument.
    Plane p = ptr(r->esi);
    if (moSupportedBuild() && enabled(p) && airborne(at<Plane>(ptr(r->esp), 0x1c))) {
        r->eax = airSlot;
        return 0x6f37af;
    }
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetCanFire(Registers* r) {
    Plane p = ptr(r->esi);
    if (!moSupportedBuild() || !enabled(p)) return 0;
    bool air = airborne(ptr(r->ebx));
    int& index = at<int>(ptr(r->esp), 0x14);
    if (!available(p, air) || (!air && index == airSlot)) {
        r->eax = 1; // FireError::AMMO
        return 0x41aa79;
    }
    if (air) index = airSlot;
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetPatrolThreats(Registers* r) {
    Plane p = ptr(r->esi);
    if (!moSupportedBuild()) return 0;
    if (guardingArea(p)) {
        // Keep Phobos' scan origin and range. Do not retain specialist filters
        // such as the economy-only bit (0x40) from a weapon's threat flags.
        r->ebx = (r->ebx & rangeMode) | airThreat | surfaceThreats;
    } else if (enabled(p) && at<int>(p, 0x5c4) == 29 && available(p, true)) {
        r->ebx |= airThreat;
    } else {
        return 0;
    }
    at<DWORD>(ptr(r->esp), 0x70) = r->ebx;
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetPatrolCandidate(Registers* r) {
    Plane p = ptr(r->edi);
    if (!moSupportedBuild() || !enabled(p)) return 0;
    if (p[stateTag] & returning) return 0x6f894f;
    return available(p, airborne(ptr(r->esi))) ? 0 : 0x6f894f;
}
CALLBACK_EXPORT DWORD __cdecl JetPatrolBuildings(Registers* r) {
    // At this point owner, detection and weapon checks have already run.
    // Allow unarmed enemy structures through the threat-only building filter.
    if (moSupportedBuild() && guardingArea(ptr(r->edi)) && at<int>(ptr(r->esp), 0x4c) == 6)
        return 0x6f8604;
    return 0;
}
CALLBACK_EXPORT DWORD __cdecl JetPlanNext(Registers* r) {
    Plane p = ptr(r->ecx);
    if (!moSupportedBuild() || !enabled(p) || !(p[stateTag] & returning)) return 0;
    r->eax = 0;
    return 0x6386d3; // planning event not queued, plain RET before the frame is allocated
}
CALLBACK_EXPORT DWORD __cdecl JetChecksum(Registers* r) {
    Plane p = ptr(r->esi);
    if (moSupportedBuild() && enabled(p)) {
        using AddInt = void (__thiscall*)(Plane, int);
        reinterpret_cast<AddInt>(gameAddress(0x4a1d50))(ptr(r->edi), (int(p[airRemaining]) << 1) | (p[stateTag] & lastAir)
                                                       | ((p[stateTag] & returning) ? 0x200 : 0));
    }
    return 0;
}
