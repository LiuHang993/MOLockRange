#include <windows.h>

// Exercise the shipped DLL through Syringe's public callback ABI in a 32-bit process.
struct Registers { DWORD origin, flags, edi, esi, ebp, esp, ebx, edx, ecx, eax; };
using Hook = DWORD (__cdecl*)(Registers*);
template<class T> void set(BYTE* dst, unsigned offset, T value) {
    *reinterpret_cast<T*>(dst + offset) = value;
}
void require(bool value, unsigned failure) { if (!value) ExitProcess(failure); }
Hook callback(HMODULE dll, const char* name) {
    return reinterpret_cast<Hook>(reinterpret_cast<void*>(GetProcAddress(dll, name)));
}
alignas(8) static BYTE team[0x5800], partner[0x5800], foe[0x5800], third[0x5800];
alignas(8) static BYTE shooter[0x520], target[0x520], bystander[0x520], ext[0x188], frame[32];
alignas(8) static BYTE mark[0x50], otherMark[0x50];
alignas(8) static BYTE buffType[0x200], buff[0x50];
static BYTE* buffs[] = {buff};
static BYTE* effects[] = {mark, otherMark};
alignas(8) static BYTE planeExt[0x188], weapon[0x160];
static void* planeMethods[257];
static bool __fastcall unoccupied(void*) { return false; }
alignas(8) static BYTE typeExt[12], unitType[128];

// Stand in for gamemd's native INI interfaces at their supported addresses.
// The test still loads and exercises the exact DLL that will be installed.
static char rules;
__attribute__((section(".mockcfg"), used)) static void* rulesPointer = &rules;
static bool repairEnabled = true;
static int repairRate = 30, repairAmount = 20, repairMaxCount = 0, repairMaxPercent = 100;
__attribute__((section(".mockread"), used))
static int __fastcall readInteger(void* ini, void*, const char* section, const char* key, int fallback) {
    require(ini == &rules, 34);
    if (!lstrcmpA(section, "REPAIRTEST")) {
        if (!lstrcmpA(key, "EngineerRepair.Rate")) return repairRate;
        if (!lstrcmpA(key, "EngineerRepair.Amount")) return repairAmount;
        if (!lstrcmpA(key, "EngineerRepair.MaxCount")) return repairMaxCount;
        if (!lstrcmpA(key, "EngineerRepair.MaxPercent")) return repairMaxPercent;
    }
    if (!lstrcmpA(section, "BASS") && !lstrcmpA(key, "RangeBonus.Versus.USDataLockAE")) return 2;
    if (!lstrcmpA(section, "BASS") && !lstrcmpA(key, "RangeBonus.Versus.OtherMark")) return 4;
    if (!lstrcmpA(section, "SCOUT") && !lstrcmpA(key, "RangeBonus.Versus.USDataLockAE")) return 1;
    if (!lstrcmpA(section, "HCRUIS") && !lstrcmpA(key, "RangeBonus.Versus.USDataLockAE")) return 2;
    if (!lstrcmpA(key, "AirCombat.Ammo") && lstrcmpA(section, "UNLISTED"))
        return !lstrcmpA(section, "FOXPRO") || !lstrcmpA(section, "LXFOXPRO") ? 4 : 2;
    if (!lstrcmpA(section, "DISABLED")) return 0;
    if (!lstrcmpA(section, "INVALID")) return -1;
    return fallback;
}

__attribute__((section(".mockstring"), used))
static int __fastcall readString(void* ini, void*, const char* section, const char* key, const char* fallback, char* buffer, int size) {
    require(ini == &rules, 115);
    require(size >= 2, 116);
    const char* value = fallback;
    if (!lstrcmpA(section, "BEAG") && !lstrcmpA(key, "AirCombat.Weapon")) value = "BlackEagleAAMissile";
    else if (!lstrcmpA(section, "BEAG") && !lstrcmpA(key, "AirCombat.EliteWeapon")) value = "BlackEagleAAMissileE";
    else if (!lstrcmpA(section, "STORM") && !lstrcmpA(key, "AirCombat.Weapon")) value = "StormchildAAMissile";
    else if (!lstrcmpA(section, "FKITE") && (!lstrcmpA(key, "AirCombat.Weapon") || !lstrcmpA(key, "AirCombat.EliteWeapon"))) value = "FKRailAA";
    else if (!lstrcmpA(section, "BADCFG") && !lstrcmpA(key, "AirCombat.Weapon")) value = "MissingAAMissile";
    lstrcpynA(buffer, value, size);
    return lstrlenA(buffer);
}

__attribute__((section(".mockbool"), used))
static bool __fastcall readBool(void* ini, void*, const char* section, const char* key, bool fallback) {
    require(ini == &rules, 130);
    if (!lstrcmpA(section, "REPAIRTEST") && !lstrcmpA(key, "EngineerRepair")) return repairEnabled;
    return fallback;
}

void jetTests(HMODULE, bool);
void engineerTests(HMODULE, bool);

extern "C" void testMain() {
    // The loader searches the executable's directory first (the temporary build directory).
    HMODULE dll = LoadLibraryA("MOLockRange.dll");
    require(dll != nullptr, 10);
    auto ground = callback(dll, "LockRangeTarget");
    auto groundApproach = callback(dll, "LockRangeGroundApproach");
    auto air = callback(dll, "LockRangeAirPosition");
    auto timing = callback(dll, "LockRangeAirTiming");
    auto approach = callback(dll, "LockRangeAirApproach");
    require(ground && groundApproach && air && timing && approach, 11);
    const DWORD gameBase = reinterpret_cast<DWORD>(GetModuleHandleA(nullptr));
    require(reinterpret_cast<DWORD>(&rulesPointer) == gameBase + 0x487048 &&
            reinterpret_cast<DWORD>(&readInteger) == gameBase + 0x1276d0, 35);
    char mode[16] = {};
    require(GetEnvironmentVariableA("MO_RANGE_TEST", mode, sizeof(mode)) != 0, 51);
    const bool alpha = !lstrcmpA(mode, "alpha2");
    const unsigned extOffset = alpha ? 0x18 : 0x34c;
    const unsigned list = alpha ? 0x2c : 0x20;
    const unsigned discard = alpha ? 0x49 : 0x45;
    if (alpha) {
        set(mark, 0x44, -1);
        set(otherMark, 0x44, -1);
    }
    set(shooter, extOffset, planeExt);
    set(planeExt, alpha ? 0x18 : 0x0c, typeExt);
    set(typeExt, 0x04, unitType);
    char* section = reinterpret_cast<char*>(unitType + 0x24);
    lstrcpyA(section, "BASS");
    set(team, 0x30, 0u); set(partner, 0x30, 1u); set(foe, 0x30, 2u); set(third, 0x30, 3u);
    set(team, 0x5788, 2u); set(partner, 0x5788, 1u);
    set(shooter, 0x21c, team); set(target, 0x21c, foe); set(target, 0x14, 3u);
    set(target, extOffset, ext); set(ext, list, effects); set(ext, list + 4, effects + 1);
    set(mark, 0x18, "USDataLockAE"); set(mark, 0x20, team);
    set(mark, 0, 300); mark[0x33] = 1;
    set(frame, 12, target);
    Registers r = {};
    r.ebp = reinterpret_cast<DWORD>(frame);
    r.esi = reinterpret_cast<DWORD>(shooter);
    auto check = [&](int before, int after, unsigned code) {
        r.edi = before;
        require(ground(&r) == 0 && static_cast<int>(r.edi) == after, code);
    };
    check(1536, 1536, 12); // No Phobos loaded.
    require(LoadLibraryExA(".\\Phobos.dll", nullptr, DONT_RESOLVE_DLL_REFERENCES) != nullptr, 13);
    if (!lstrcmpA(mode, "unknown")) {
        check(1536, 1536, 52);
        r.esi = 1; r.edi = 1;
        require(approach(&r) == 0 && timing(&r) == 0 && air(&r) == 0 && groundApproach(&r) == 0, 53);
        ExitProcess(0);
    }
    check(1536, 2048, 14); // BASS has only its unit entry, with no effect on the shooter.
    set(mark, 0x28, target); check(1536, 1536, 54);
    set(mark, 0x28, 0u); set(partner, 0x5788, 5u);
    set(mark, 0x20, partner); check(1536, 1536, 55);
    set(partner, 0x5788, 1u); set(mark, 0x20, team);
    lstrcpyA(section, "HCRUIS"); check(1536, 2048, 50);
    lstrcpyA(section, "SCOUT"); check(1536, 1792, 36);
    lstrcpyA(section, "UNLISTED"); check(1536, 1536, 37);
    lstrcpyA(section, "DISABLED"); check(1536, 1536, 44);
    lstrcpyA(section, "INVALID"); check(1536, 1536, 45);
    lstrcpyA(section, "BASS");
    set(mark, 0x18, "UnconfiguredAE"); check(1536, 1536, 38);
    set(mark, 0x18, "USDataLockAE");
    set(shooter, 0x21c, partner); check(1536, 2048, 15);
    set(shooter, 0x21c, third); check(1536, 1536, 16);
    set(shooter, 0x21c, team); set(target, 0x21c, partner); check(1536, 1536, 17);
    set(target, 0x21c, foe); set(frame, 12, bystander); check(1536, 1536, 18);
    set(frame, 12, target); set(mark, 0, 0); check(1536, 1536, 19);
    set(mark, 0, 1); set(mark, 0x20, third); check(1536, 1536, 20);
    set(otherMark, 0x18, "USDataLockAE"); set(otherMark, 0x20, partner);
    set(otherMark, 0, 600); otherMark[0x33] = 1; set(ext, list + 4, effects + 2);
    check(1536, 2048, 21); set(mark, 0x20, team); check(1536, 2048, 22);
    set(otherMark, 0x18, "OtherMark"); check(1536, 2560, 39);
    otherMark[0x33] = 0; check(1536, 2048, 40);
    otherMark[0x33] = 1; otherMark[discard] = 1; check(1536, 2048, 41);
    otherMark[discard] = 0;
    set(otherMark, 0, -1); check(1536, 2560, 42);
    set(otherMark, 0x18, "USDataLockAE");
    check(0x7ffffffe, 0x7ffffffe, 43);
    check(-512, -512, 23); check(0, 0, 24);
    r.edi = reinterpret_cast<DWORD>(shooter); r.esi = reinterpret_cast<DWORD>(target); r.eax = 1536;
    require(air(&r) == 0 && r.eax == 2048, 25);
    r.esi = reinterpret_cast<DWORD>(shooter); set(shooter, 0x2b4, target); r.eax = 1536;
    require(timing(&r) == 0 && r.eax == 2048, 26);
    set(shooter, 0x2b4, bystander); r.eax = 1536;
    require(timing(&r) == 0 && r.eax == 1536, 27);
    // Call the real pinned Phobos range function with a plane that has no other modifiers.
    set(shooter, 0x2b4, target); set(shooter, extOffset, planeExt);
    planeMethods[0x400 / 4] = reinterpret_cast<void*>(&unoccupied);
    set(shooter, 0, planeMethods); set(weapon, 0xb4, 1536);
    r.edi = reinterpret_cast<DWORD>(weapon); r.eax = 2047;
    require(approach(&r) == 0x418117, 28);
    require(r.eax == 2047 && r.edi == reinterpret_cast<DWORD>(weapon), 56);
    set(weapon, 0xb4, -512); r.eax = 1; require(approach(&r) == 0, 57);
    set(weapon, 0xb4, 1536);
    r.eax = 2048; require(approach(&r) == 0, 29);
    // Real Phobos reads the plane's own AE vector and multiplies range by 1.5.
    // The target contributes another 2 cells, once, after Phobos (1536*1.5+512).
    const unsigned modifier = alpha ? 0x5c : 0x54;
    set(planeExt, list, buffs); set(planeExt, list+4, buffs+1);
    set(buff, 0, 60); buff[0x33] = 1;
    set(buff, 0x1c, shooter); set(buff, 0x18, buffType);
    set(buffType, alpha ? 0x158 : 0xe8, 1.5);
    planeExt[modifier] = 1;
    r.eax = 2815; require(approach(&r) == 0x418117, 58);
    r.eax = 2816; require(approach(&r) == 0, 59);
    planeExt[modifier] = 0;
    lstrcpyA(section, "SCOUT");
    r.eax = 1791; require(approach(&r) == 0x418117, 46);
    r.eax = 1792; require(approach(&r) == 0, 47);
    lstrcpyA(section, "BASS");
    set(shooter, 0x21c, third); r.eax = 1537; require(approach(&r) == 0, 30);
    r.ebx = reinterpret_cast<DWORD>(shooter); r.edi = 1536;
    require(groundApproach(&r) == 0 && r.edi == 1536, 31);
    set(shooter, 0x21c, team); require(groundApproach(&r) == 0 && r.edi == 2048, 32);
    set(shooter, 0x2b4, bystander); r.edi = 1536;
    require(groundApproach(&r) == 0 && r.edi == 1536, 33);
    jetTests(dll, alpha);
    engineerTests(dll, alpha);
    ExitProcess(0);
}

alignas(8) static BYTE erUnit[0x520], erEng1[0x520], erEng2[0x520], erKnight[0x520], erFake[0x520];
alignas(8) static BYTE erUnitExt[0x40], erUnitTypeExt[8];
alignas(8) static BYTE erEngExt[0x40], erEngTypeExt[8], erKnightExt[0x40], erKnightTypeExt[8];
alignas(8) static BYTE erFakeExt[0x40], erFakeTypeExt[8];
alignas(8) static BYTE erUnitType[0x1000], erEngType[0x1000], erKnightType[0x1000], erFakeType[0x1000];

void engineerTests(HMODULE dll, bool alpha) {
    auto tick = callback(dll, "EngineerRepairTick");
    require(tick != nullptr, 210);
    const unsigned technoExtOffset = alpha ? 0x18 : 0x34c;
    const unsigned typeExtOffset = alpha ? 0x18 : 0x0c;
    auto wire = [&](BYTE* object, BYTE* ext, BYTE* typeExt, BYTE* type) {
        set(object, technoExtOffset, ext);
        set(ext, typeExtOffset, typeExt);
        set(typeExt, 4, type);
    };
    wire(erUnit, erUnitExt, erUnitTypeExt, erUnitType);
    wire(erEng1, erEngExt, erEngTypeExt, erEngType);
    wire(erEng2, erEngExt, erEngTypeExt, erEngType);
    wire(erKnight, erKnightExt, erKnightTypeExt, erKnightType);
    wire(erFake, erFakeExt, erFakeTypeExt, erFakeType);
    lstrcpyA(reinterpret_cast<char*>(erUnitType + 0x24), "REPAIRTEST");
    lstrcpyA(reinterpret_cast<char*>(erEngType + 0x24), "FENGINEER");
    lstrcpyA(reinterpret_cast<char*>(erKnightType + 0x24), "KNIGHT");
    lstrcpyA(reinterpret_cast<char*>(erFakeType + 0x24), "ENGINEER");
    erEngType[0xec3] = 1;
    set(erUnitType, 0xa0, 1000);
    BYTE* gameBase = reinterpret_cast<BYTE*>(GetModuleHandleA(nullptr));
    int& frame = *reinterpret_cast<int*>(gameBase + 0x68ed84);
    const DWORD eng1 = reinterpret_cast<DWORD>(erEng1);
    const DWORD eng2 = reinterpret_cast<DWORD>(erEng2);
    auto passengers = [&](int count, DWORD first, DWORD second = 0) {
        set(erEng1, 0x30, second);
        set(erEng2, 0x30, 0u);
        set(erKnight, 0x30, 0u);
        set(erFake, 0x30, 0u);
        set(erUnit, 0x114, count);
        set(erUnit, 0x118, first);
    };
    auto call = [&](int at, int expected) {
        frame = at;
        Registers r = {};
        r.ecx = reinterpret_cast<DWORD>(erUnit);
        require(tick(&r) == 0 && r.ecx == reinterpret_cast<DWORD>(erUnit), 211);
        require(*reinterpret_cast<int*>(erUnit + 0x6c) == expected, 212);
    };
    repairEnabled = true; repairRate = 30; repairAmount = 20; repairMaxCount = 0; repairMaxPercent = 100;
    set(erUnit, 0x6c, 100);
    passengers(1, eng1);
    call(30, 120);  // one engineer, due frame: Amount per engineer
    call(31, 120);  // off-cycle frame: no heal
    call(60, 140);
    passengers(2, eng1, eng2);
    call(90, 180);  // two engineers: counted independently
    repairMaxCount = 1;
    call(120, 200); // MaxCount caps the number of counted engineers
    repairMaxCount = 0;
    repairMaxPercent = 50;
    set(erUnit, 0x6c, 490);
    call(150, 500); // MaxPercent caps at 50% of Strength
    call(180, 500); // already at the cap: no over-heal
    repairMaxPercent = 100;
    repairEnabled = false;
    set(erUnit, 0x6c, 100);
    call(210, 100); // boolean switch must be yes
    repairEnabled = true;
    passengers(1, reinterpret_cast<DWORD>(erKnight));
    call(240, 100); // non-engineer passenger ignored
    passengers(1, reinterpret_cast<DWORD>(erFake));
    call(270, 100); // Engineer=no type ignored
    passengers(1, eng1);
    repairAmount = 0;
    call(300, 100);
    repairAmount = 20;
    repairRate = 0; // invalid rate falls back to the default 30 frames
    call(330, 120);
    call(331, 120);
    repairRate = 30;
    set(erUnit, 0x6c, 0);
    call(360, 0);   // dead/zero-health unit is not revived
    set(erUnit, 0x6c, 100);
    passengers(0, 0);
    call(390, 100); // no passengers: no healing
}
