#pragma once
#include <windows.h>

// Syringe's 32-bit callback frame. Returning zero replays the original instructions.
struct Registers {
    DWORD origin, flags, edi, esi, ebp, esp, ebx, edx, ecx, eax;
};
struct Handshake {
    int size, hooks;
    DWORD checksum, fileSize, timestamp, crc;
    int messageCapacity;
    char* message;
};
#define CALLBACK_EXPORT extern "C" __declspec(dllexport)
bool moSupportedBuild();
BYTE* moGameBase();
bool moAmmoPipOffset(const BYTE* plane, POINT& delta);
