#include "syringe_abi.h"

using Hook = DWORD (__cdecl*)(Registers*);
Hook callback(HMODULE, const char*);
void require(bool, unsigned);

// Test-only routines from the fingerprinted executable. IsReadyToCommence has
// no external references. MissionClass::Commence reads the scenario frame.
extern "C" bool __thiscall nativeReadyToCommence(BYTE*);
extern "C" bool __thiscall nativeCommence(BYTE*);
extern "C" DWORD __cdecl nativeTargetMask(DWORD);
asm(R"(
.text
# Native threat flags to AbstractType mask, with no extra specialist filters.
_nativeTargetMask:
push %edi
push %ebx
mov 12(%esp), %ebx
xor %edi, %edi
sub $0x74, %esp
mov %ebx, 0x70(%esp)
.incbin "gamemd.exe", 0x2f8f29, 0x4d
mov 0x14(%esp), %eax
add $0x74, %esp
pop %ebx
pop %edi
ret
_nativeReadyRaw:
.incbin "gamemd.exe", 0x1b5e0, 0x2e
_nativeCommenceRaw:
# Relocate the two absolute frame reads if Windows rebases this test host.
.incbin "gamemd.exe", 0x1b3570, 0x20
.long _jetScenarioFrame
.incbin "gamemd.exe", 0x1b3594, 0x1b
.long _jetScenarioFrame
.incbin "gamemd.exe", 0x1b35b3, 0x1f
_nativeReadyToCommence:
call _nativeReadyRaw
movzbl %al, %eax
ret
_nativeCommence:
call _nativeCommenceRaw
movzbl %al, %eax
ret
)");

namespace {
using Bytes = BYTE*;
template<class T> T& field(Bytes p, unsigned offset) { return *reinterpret_cast<T*>(p + offset); }
DWORD addr(void* p) { return reinterpret_cast<DWORD>(p); }
alignas(8) BYTE jet[0x6d8], type[0xe10], victim[0xa0], missile[0x160], blackEagle[0x160], blackEagleE[0x160], storm[0x160], kite[0x160], stack[0x90];
void* victimTable[32];
BYTE* weapons[] = {missile, blackEagle, blackEagleE, storm, kite};
__attribute__((section(".mockjets"), used, aligned(1))) void* aircraftTable[0x4ac / 4];
__attribute__((section(".mockweapons"), used, aligned(1))) BYTE registry[0x18];

struct Pip { int frame, x, y; };
Pip pips[16];
int drawn;
__attribute__((section(".mockdraw"), used, aligned(1)))
void __fastcall recordPip(DWORD surface, DWORD palette, DWORD shape, int frame,
                          POINT* point, DWORD bounds, int flags, int a, int b, int c,
                          int brightness, int d, int e, int f, int g, int h) {
    require(surface == 0x2222 && palette == 0x1111 && shape == 0x3333 && bounds == 0x4444, 146);
    require(flags == 0x600 && brightness == 1000 && !(a|b|c|d|e|f|g|h) && drawn < 16, 147);
    pips[drawn++] = {frame, point->x, point->y};
}

Hook selectWeapon, canFire, threats, candidate, buildings, planNext, laserOrigin, reload;
bool flying, simulateShot;
int expectedStock, launchCount;
Hook phobosFire, phobosFireAgain, phobosFighterDelay, followupShot, phobosPatrol;
bool followup;
int intercepted, returned;
BYTE airport;
BYTE typeExt[0x980];
bool __fastcall canPatrol(void*) { return true; }
void* __fastcall coordinates(void*, void*, int* result) {
    result[0] = result[1] = 1024;
    result[2] = 0;
    return result;
}
bool __fastcall scan(void*, void*, int* origin, int mode) {
    require(origin[0] == 1024 && mode == 2, 108);
    Registers q{};
    q.esi = q.edi = addr(jet); q.esp = addr(stack); q.ebx = 0x40 | mode;
    threats(&q);
    require(q.ebx == 0x3e && field<DWORD>(stack, 0x70) == q.ebx, 71);
    require(nativeTargetMask(q.ebx) == 0x8046, 160);
    q.esi = addr(victim);
    require(candidate(&q) == 0 && field<Bytes>(jet, 0x2b4) == victim, 72);
    field<int>(stack, 0x4c) = flying ? 2 : 6;
    require(buildings(&q) == (flying ? 0u : 0x6f8604u), 161);
    q.esi = addr(jet); q.ebx = addr(victim);
    field<Bytes>(stack, 0x1c) = victim;
    require(selectWeapon(&q) == (flying ? 0x6f37afu : 0u), 162);
    field<int>(stack, 0x14) = 0;
    require(!canFire(&q) && field<int>(stack, 0x14) == (flying ? 2 : 0), 163);
    return true;
}
void __fastcall queueMission(void*, void*, int code, int) {
    require(code == 1, 109);
    ++intercepted;
}
bool __fastcall returnToDock(Bytes p, void*, int first, int second) {
    require(!first && second && field<int>(p, 0x2fc) == 0, 115);
    require(!field<Bytes>(p, 0x218) && !field<Bytes>(p, 0x2b4) && field<int>(p, 0x5c4) == -1, 116);
    field<int>(p, 0xb4) = 7;
    field<Bytes>(p, 0x5a4) = &airport;
    ++returned;
    return true;
}
void __fastcall clearRoute(Bytes p) {
    field<int>(p, 0x5c4) = -1;
    field<Bytes>(p, 0x5c8) = nullptr;
    p[0x5d1] = 0;
}
BYTE technoExt[0x240], weaponExt[0x80];
void* aircraftInterface[8];
int __stdcall isStrafing(void*) { return 0; }
void* __fastcall getWeapon(Bytes p, void*, int slot) {
    require(p == jet && slot == 2, 101);
    return type + 0x898 + slot * 28;
}
void* __fastcall launch(Bytes p, void*, Bytes target, int slot) {
    require(p == jet && target == victim && slot == 2, 102);
    ++launchCount;
    // The real Phobos burst calls this once per shot. Start with an off-map
    // beam and move the mock aircraft between samples, including its altitude.
    Registers beam{};
    beam.esi = addr(p);
    beam.esp = addr(stack);
    field<Bytes>(stack, 0x4c) = target;
    for (int n = 0; n < 3; ++n) {
        field<int>(p, 0x9c + n*4) = (n + 1)*256 + launchCount;
        field<int>(stack, 0x30 + n*4) = -8192;
    }
    field<int>(stack, 0x50) = 1;
    laserOrigin(&beam);
    require(field<int>(stack, 0x30) == -8192, 127);
    field<int>(stack, 0x50) = slot;
    laserOrigin(&beam);
    bool isStorm = !lstrcmpA(reinterpret_cast<char*>(type + 0x24), "STORM");
    for (int n = 0; n < 3; ++n) {
        int expected = isStorm ? field<int>(p, 0x9c + n*4) : -8192;
        require(field<int>(stack, 0x30 + n*4) == expected, 128);
    }
    require(field<Bytes>(stack, 0x4c) == target, 129);
    return nullptr;
}
void __fastcall clearTarget(Bytes p, void*, Bytes target) {
    require(target == nullptr, 103);
    field<Bytes>(p, 0x2b4) = target;
}
void __fastcall clearDestination(Bytes, void*, Bytes target, int) {
    require(target == nullptr, 104);
}
bool __fastcall targetAir(void*) { return flying; }
int __fastcall missionTick(Bytes p) {
    require(p == jet && field<int>(p, 0x2fc) == expectedStock, 67);
    Registers q{};
    q.esi = addr(jet); q.ebx = addr(victim); q.esp = addr(stack);
    field<Bytes>(stack, 0x1c) = victim;
    require(selectWeapon(&q) == (flying ? 0x6f37afu : 0u), 68);
    if (flying) require(q.eax == 2, 69);
    field<int>(stack, 0x14) = flying ? 2 : 0;
    DWORD continuation = canFire(&q);
    require(expectedStock ? continuation == 0 : continuation == 0x41aa79 && q.eax == 1, 70);
    if (simulateShot && expectedStock > 0) {
        if (flying) {
            Registers fire{};
            fire.esi = addr(p);
            const int before = launchCount;
            if (followup) {
                require(phobosFireAgain(&fire) == 0x4186d7 && !p[0x6c8], 123);
                followupShot(&fire);
            } else {
                require(phobosFire(&fire) == 0x418478, 124);
                // The native non-strafing Fighter branch calls Phobos' Delay1B after firing.
                require(phobosFighterDelay(&fire) == 0x418539 && field<int>(p, 0xbc) == 1 && p[0x6d2], 118);
            }
            Bytes weapon = field<Bytes>(type, 0x898 + 2 * 28);
            if (!followup) require(fire.eax == static_cast<DWORD>(field<int>(weapon, 0xb0)), 126);
            require(launchCount == before + field<int>(weapon, 0x9c), 105);
            require(field<int>(p, 0x2fc) == expectedStock && p[0x6c8], 106);
        } else p[0x6c8] = 1;
    }
    return 17;
}
}

void jetTests(HMODULE dll, bool alpha) {
    auto phobos = GetModuleHandleA("Phobos.dll");
    phobosFire = callback(phobos, "AircraftClass_Mission_Attack_FireAtTarget_BurstFix");
    require(phobosFire != nullptr, 100);
    phobosFireAgain = callback(phobos, "AircraftClass_Mission_Attack_FireAtTarget2_BurstFix");
    phobosFighterDelay = callback(phobos, "AircraftClass_Mission_Attack_Delay1B");
    followupShot = callback(dll, "JetFollowupShot");
    require(phobosFireAgain && followupShot && phobosFighterDelay, 125);
    field<Bytes>(jet, alpha ? 0x18 : 0x34c) = technoExt; field<int>(technoExt, alpha ? 0x188 : 0xc0) = 2;
    field<Bytes>(technoExt, alpha ? 0x18 : 0x0c) = typeExt;
    BYTE* allWeapons[] = {missile, blackEagle, blackEagleE, storm, kite};
    for (BYTE* weapon : allWeapons) {
        field<Bytes>(weapon, 0x18) = weaponExt;
        field<int>(weapon, 0x9c) = weapon == blackEagle || weapon == storm ? 2 : 1;
        field<int>(weapon, 0xb0) = weapon == blackEagle ? 10 : weapon == storm ? 20 : 30;
    }
    if (alpha) {
        // Explicit per-weapon settings avoid an uninitialized global RulesExt in this fixture.
        weaponExt[0x51] = 1;
        weaponExt[0x52] = weaponExt[0x53] = 1;
    } else weaponExt[0x4d] = 1;
    field<void*>(jet, 0x6c0) = aircraftInterface;
    aircraftInterface[0x18/4] = reinterpret_cast<void*>(&isStrafing);
    aircraftTable[0x3f8/4] = reinterpret_cast<void*>(&getWeapon);
    aircraftTable[0x3cc/4] = reinterpret_cast<void*>(&launch);
    aircraftTable[0x3c8/4] = reinterpret_cast<void*>(&clearTarget);
    aircraftTable[0x480/4] = reinterpret_cast<void*>(&clearDestination);
    phobosPatrol = callback(phobos, "AircraftClass_Mission_AreaGuard");
    require(phobosPatrol != nullptr, 107);
    field<Bytes>(type, alpha ? 0x18 : 0xdf4) = typeExt;
    const int areaGuard = alpha ? 0x8ae : 0x848;
    typeExt[areaGuard] = typeExt[areaGuard+1] = 1;
    field<Bytes>(jet, 0x218) = victim;
    field<int>(jet, 0x180) = -1;
    victimTable[0x48/4] = reinterpret_cast<void*>(&coordinates);
    aircraftTable[0x2ac/4] = reinterpret_cast<void*>(&canPatrol);
    aircraftTable[0x39c/4] = reinterpret_cast<void*>(&scan);
    aircraftTable[0x1e8/4] = reinterpret_cast<void*>(&queueMission);
    aircraftTable[0x484/4] = reinterpret_cast<void*>(&returnToDock);
    aircraftTable[0x4a8/4] = reinterpret_cast<void*>(&clearRoute);
    auto create = callback(dll, "JetCreated");
    auto attack = callback(dll, "JetAttack");
    auto patrol = callback(dll, "JetPatrol");
    auto tick = callback(dll, "JetTick");
    auto load = callback(dll, "JetLoaded");
    selectWeapon = callback(dll, "JetSelect"); canFire = callback(dll, "JetCanFire");
    threats = callback(dll, "JetPatrolThreats"); candidate = callback(dll, "JetPatrolCandidate");
    buildings = callback(dll, "JetPatrolBuildings");
    planNext = callback(dll, "JetPlanNext");
    laserOrigin = callback(dll, "JetLaserOrigin");
    reload = callback(dll, "JetReload");
    require(buildings && planNext && laserOrigin && reload, 117);
    require(create && attack && patrol && tick && load && selectWeapon && canFire && threats && candidate, 60);
    const DWORD base = addr(GetModuleHandleA(nullptr));
    require(addr(aircraftTable) == base + 0x3e22a4 && addr(registry) == base + 0x487568, 61);
    field<BYTE**>(registry, 4) = weapons;
    field<int>(registry, 0x10) = 5;
    lstrcpyA(reinterpret_cast<char*>(missile + 0x24), "JetInterceptMissile");
    lstrcpyA(reinterpret_cast<char*>(blackEagle + 0x24), "BlackEagleAAMissile");
    lstrcpyA(reinterpret_cast<char*>(blackEagleE + 0x24), "BlackEagleAAMissileE");
    lstrcpyA(reinterpret_cast<char*>(storm + 0x24), "StormchildAAMissile");
    field<void*>(jet, 0) = aircraftTable; field<void*>(victim, 0) = victimTable;
    field<DWORD>(victim, 0x14) = 1;
    victimTable[0x54/4] = reinterpret_cast<void*>(&targetAir);
    aircraftTable[0x210/4] = reinterpret_cast<void*>(&missionTick);
    field<Bytes>(jet, 0x6c4) = type; field<Bytes>(jet, 0x2b4) = victim;
    auto& total = field<int>(jet, 0x2fc);
    lstrcpyA(reinterpret_cast<char*>(kite + 0x24), "FKRailAA");
    const char* names[] = {"BEAG","ORCA","STORM","FOX","LXFOX","FKITE","FOXPRO","LXFOXPRO"};
    const int ground[] = {1,1,1,2,2,2,3,3};
    BYTE* regular[] = {blackEagle, missile, storm, missile, missile, kite, missile, missile};
    BYTE* elite[] = {blackEagleE, missile, storm, missile, missile, kite, missile, missile};
    Registers r{};
    r.esi = r.edi = addr(jet); r.esp = addr(stack);
    // An ordinary firer must follow the stock weapon selection, even while scanning an airborne target.
    Registers normal{};
    normal.esi = addr(victim);
    normal.esp = addr(stack);
    normal.eax = 37;
    field<Bytes>(stack, 0x1c) = victim;
    flying = true;
    require(selectWeapon(&normal) == 0 && normal.eax == 37, 113);
    for (int i = 0; i < 8; ++i) {
        lstrcpyA(reinterpret_cast<char*>(type + 0x24), names[i]);
        const int capacity = i >= 6 ? 4 : 2;
        total = field<int>(type, 0x684) = ground[i] + capacity;
        create(&r);
        require(jet[0x6d7] == 0xa6, 80+i);
        require(jet[0x6cb] == capacity && jet[0x6d6] == capacity, 90+i);
        require(field<Bytes>(type, 0x898+56) == regular[i] && field<Bytes>(type, 0xa94+56) == elite[i], 63);
        auto run = [&](bool air, bool guard, bool fire, int stock) {
            field<int>(jet, 0xac) = guard ? 11 : 1;
            field<int>(jet, 0xb4) = -1;
            field<Bytes>(jet, 0x218) = victim;
            field<Bytes>(jet, 0x2b4) = victim;
            flying = air; simulateShot = fire; expectedStock = stock;
            r.origin = guard ? 0x5b31dc : 0x5b3176;
            if (guard && stock) {
                int before = total;
                require(patrol(&r) == 0 && total == before, 164);
                const int aa = jet[0x6d6], tag = jet[0x6d7];
                require((air ? aa : total - aa) == stock, 165);
                field<int>(jet, 0xbc) = 0;
                Registers guardRegs{};
                guardRegs.esi = addr(jet);
                const int beforeAttack = intercepted, beforeReturn = returned;
                require(phobosPatrol(&guardRegs) == 0x41a9da, 110);
                require(intercepted == beforeAttack + 1 && returned == beforeReturn, 111);
                require(total == before && jet[0x6d6] == aa && jet[0x6d7] == tag, 166);
                return;
            }
            bool exhausted = !stock || (fire && air && stock == 1);
            require((guard ? patrol : attack)(&r) == r.origin + 6 && r.eax == (exhausted ? 1u : 17u), 64);
        };
        run(false, true, false, ground[i]);
        run(true, true, false, capacity);
        // No ground order during this sortie. Run the final AA volley through
        // Phobos' real Fighter delay, then advance the queued airport mission.
        jet[0x6d4] = 1;
        for (int n = capacity; n > 0; --n) run(true, false, true, n);
        require(total == ground[i] && !jet[0x6d6] && field<int>(jet, 0xb4) == 7, 130);
        require(!jet[0x6d2] && field<Bytes>(jet, 0x5a4) == &airport, 131);
        // An older save can already have the pad queued while the firing pass
        // is still locked. Keep the pad reference when recovering that order.
        jet[0x6d2] = 1;
        field<Bytes>(jet, 0x218) = &airport;
        require(!nativeReadyToCommence(jet), 138);
        load(&r);
        tick(&r);
        const int beforeRetry = returned;
        require(attack(&r) == r.origin + 6 && returned == beforeRetry, 133);
        require(field<Bytes>(jet, 0x218) == &airport && field<Bytes>(jet, 0x5a4) == &airport, 134);
        // AircraftClass::IsReadyToCommence (0x41b5e0) in Mission::Attack.
        require(nativeReadyToCommence(jet) && nativeCommence(jet), 137);
        require(field<int>(jet, 0xac) == 7, 132);
        for (int n = 1; n <= capacity; ++n) {
            ++total;
            tick(&r);
            require(total == ground[i] + n, 135);
        }
        require(!(jet[0x6d7] & 8), 136);
        for (int n=capacity; n>2; --n) run(true, false, true, n);
        run(true, false, true, 2);
        require(total == ground[i]+1 && jet[0x6d6] == 1, 65);
        run(false, true, false, ground[i]);
        run(false, false, true, ground[i]);
        // Retarget between a ground burst and its deferred debit.
        field<int>(jet, 0x5c4) = 29;
        field<Bytes>(jet, 0x5c8) = victim;
        jet[0x5d1] = 1;
        followup = true;
        run(true, false, true, 1);
        followup = false;
        require(total == ground[i]-1 && jet[0x6d6] == 0, 66);
        require(field<int>(jet, 0xb4) == 7 && !field<Bytes>(jet,0x5c8), 119);
        load(&r); tick(&r);
        Registers scanRegs{};
        scanRegs.edi = scanRegs.ecx = addr(jet); scanRegs.esi = addr(victim);
        require(planNext(&scanRegs) == 0x6386d3 && candidate(&scanRegs) == 0x6f894f, 120);
        flying = false;
        require(candidate(&scanRegs) == 0x6f894f, 121);
        run(true, true, false, 0);
        run(false, true, false, 0);
        if (ground[i]>1) run(false, false, false, ground[i]-1);
        // Native dock service adds one unit at a time to the shared display.
        ++total; run(false, false, false, ground[i]);
        ++total; run(true, true, false, 1);
        ++total; run(true, true, false, 2);
        total += capacity - 2;
        tick(&r);
        require(planNext(&scanRegs) == 0, 122);
        // Opposite order: drop the entire ground load before intercepting.
        for (int n=ground[i]; n>0; --n) {
            run(false, false, true, n);
            field<int>(jet, 0xac) = 2;
            tick(&r);  // New order before the native deferred debit.
        }
        // Empty ground magazine: forget a stale surface target but keep looking for aircraft.
        field<int>(jet, 0xac) = 11;
        field<Bytes>(jet, 0x2b4) = victim;
        require(!patrol(&r) && !field<Bytes>(jet, 0x2b4), 167);
        require(candidate(&scanRegs) == 0x6f894f, 168);
        run(true, true, false, capacity);
        for (int n=capacity; n>1; --n) run(true, false, true, n);
        require(total == 1 && jet[0x6d6] == 1, 73);
        load(&r); tick(&r);
        run(true, false, false, 1);
        run(false, false, false, 0);
    }
    // No target: the last AA round leaves only ground ammunition. JetTick must
    // still queue the return instead of letting the old patrol route fly off-map.
    lstrcpyA(reinterpret_cast<char*>(type + 0x24), "BEAG");
    field<int>(type, 0x684) = 3;
    field<int>(type, 0x6cb) = 2;
    create(&r);
    field<int>(jet, 0xac) = 11;
    field<int>(jet, 0xb4) = -1;
    field<int>(jet, 0x5c4) = -1;
    field<Bytes>(jet, 0x5c8) = nullptr;
    field<Bytes>(jet, 0x218) = nullptr;
    field<Bytes>(jet, 0x2b4) = nullptr;
    field<int>(jet, 0x2fc) = 1;
    jet[0x6d6] = 0;
    jet[0x6d2] = 0;
    jet[0x6d7] &= ~8;
    const int beforeEmpty = returned;
    tick(&r);
    require(returned == beforeEmpty + 1 && field<int>(jet, 0xb4) == 7, 139);
    require(field<int>(jet, 0x2fc) == 1 && !jet[0x6d6] && (jet[0x6d7] & 8), 140);
    // The same route can be Mission_Move when the patrol uses waypoints.
    create(&r);
    field<int>(jet, 0xac) = 2;
    field<int>(jet, 0xb4) = -1;
    field<int>(jet, 0x5c4) = -1;
    field<Bytes>(jet, 0x5c8) = nullptr;
    field<Bytes>(jet, 0x218) = nullptr;
    field<Bytes>(jet, 0x2b4) = nullptr;
    field<int>(jet, 0x2fc) = 1;
    jet[0x6d6] = 0;
    jet[0x6d2] = 0;
    jet[0x6d7] &= ~8;
    const int beforeMove = returned;
    tick(&r);
    require(returned == beforeMove + 1 && field<int>(jet, 0xb4) == 7, 141);
    require(field<int>(jet, 0x2fc) == 1 && !jet[0x6d6] && (jet[0x6d7] & 8), 142);
    auto dockReload = callback(dll, "JetDockReload");
    auto draw = callback(dll, "JetDrawAmmo");
    require(dockReload && draw, 148);
    Registers service{}, hud{};
    service.esi = hud.ebp = addr(jet);
    hud.esp = addr(stack);
    field<int>(stack, 0x14) = 5;
    field<int>(stack, 0x50) = 100; field<int>(stack, 0x54) = 110;
    field<int>(stack, 0x58) = 4; field<int>(stack, 0x80) = 0x4444;
    field<int>(typeExt, alpha ? 0x44c : 0x50c) = -2; field<int>(typeExt, alpha ? 0x450 : 0x510) = 3;
    for (int i = 0; i < 8; ++i) {
        lstrcpyA(reinterpret_cast<char*>(type + 0x24), names[i]);
        int gc = ground[i], ac = i >= 6 ? 4 : 2;
        field<int>(type, 0x684) = gc + ac;
        create(&r);
        for (int g = 0; g <= gc; ++g) for (int a = 0; a <= ac; ++a) {
            total = g + a; jet[0x6d6] = a;
            Registers check{};
            check.edi = addr(jet); check.esi = addr(victim);
            field<int>(jet, 0xac) = 11;
            flying = false;
            require(candidate(&check) == (g ? 0u : 0x6f894fu), 172);
            flying = true;
            require(candidate(&check) == (a ? 0u : 0x6f894fu), 173);
            require(total == g + a && jet[0x6d6] == a, 174);
            drawn = 0;
            require(draw(&hud) == 0x70a4ec && drawn == gc + ac, 149);
            for (int j = 0; j < drawn; ++j) {
                int expected = j < gc ? (j < g ? 13 : 14) : (j - gc < a ? 16 : 14);
                require(pips[j].frame == expected && pips[j].x == 98 + 4*(j + (j >= gc))
                        && pips[j].y == 113, 150);
            }
            require(total == g + a && jet[0x6d6] == a, 151);
            if (g == gc && a == ac) continue; // native handler replies "full" before the hook
            const int nextAir = a + (a < ac);
            const int nextTotal = g + (g < gc) + nextAir;
            service.eax = 1; service.edi = total + 1;
            require(!dockReload(&service) && service.edi == DWORD(nextTotal) && service.eax == 1, 152);
            total = service.edi; // replay original store
            require(total == nextTotal && jet[0x6d6] == nextAir, 153);
            total = g + a + 1; jet[0x6d6] = a; service.edi = total;
            require(!reload(&service) && total == nextTotal && jet[0x6d6] == nextAir, 154);
        }
    }
    // Neither a direct order nor ordinary movement should gain AreaGuard's target flags.
    field<int>(jet, 0x5c4) = -1;
    field<int>(stack, 0x4c) = 6;
    for (int order = 1; order <= 2; ++order) {
        field<int>(jet, 0xac) = order;
        r.ebx = 0x42;
        threats(&r);
        require(r.ebx == 0x42 && !buildings(&r), 175);
    }
    // Waypoint patrol still adds only the airborne bit.
    field<int>(jet, 0x5c4) = 29;
    threats(&r);
    require(r.ebx == 0x46 && !buildings(&r), 176);
    field<int>(jet, 0x5c4) = -1;
    // One ground round still awaits the native end-of-pass debit.
    total = 7; jet[0x6d6] = 4; jet[0x6c8] = 1; jet[0x6d7] &= ~1;
    drawn = 0;
    require(draw(&hud) == 0x70a4ec && pips[2].frame == 14 && pips[3].frame == 16
            && total == 7 && jet[0x6c8] == 1 && jet[0x6d6] == 4, 158);
    jet[0x6c8] = 0;
    // A larger magazine still uses a bounded native HUD width per group.
    field<int>(stack, 0x14) = 2;
    total = 3; jet[0x6d6] = 2; drawn = 0;
    require(draw(&hud) == 0x70a4ec && drawn == 4 && pips[0].frame == 13
            && pips[1].frame == 14 && pips[2].frame == 16 && pips[3].frame == 14, 159);
    // Ares can configure its timer to add more than one round, or zero.
    total = 2; jet[0x6d6] = 0; service.edi = 1;
    require(!reload(&service) && total == 4 && jet[0x6d6] == 2, 155);
    service.edi = total + 1;
    require(!reload(&service) && total == 4 && jet[0x6d6] == 2, 156);
    lstrcpyA(reinterpret_cast<char*>(type + 0x24), "BADCFG");
    field<int>(type, 0x684) = 3;
    create(&r);
    require(field<Bytes>(type, 0x898+56) == missile && field<Bytes>(type, 0xa94+56) == missile, 114);
    lstrcpyA(reinterpret_cast<char*>(type + 0x24), "UNLISTED");
    create(&r); require(attack(&r) == 0 && patrol(&r) == 0, 74);
    // Single-magazine aircraft get the broader search only in AreaGuard.
    r.ebx = 0x41;
    field<int>(stack, 0x4c) = 6;
    field<int>(jet, 0xac) = 1;
    threats(&r);
    require(r.ebx == 0x41 && !buildings(&r), 169);
    field<int>(jet, 0xac) = 11;
    threats(&r);
    require(r.ebx == 0x3d && buildings(&r) == 0x6f8604, 170);
    r.edi = r.esi = addr(victim); r.ebx = 0x42;
    threats(&r);
    require(r.ebx == 0x42 && !buildings(&r), 171);
    drawn = 0; service.edi = 19;
    require(draw(&hud) == 0 && !drawn && !dockReload(&service) && service.edi == 19, 157);
}
