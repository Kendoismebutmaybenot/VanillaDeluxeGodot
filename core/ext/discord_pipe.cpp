// See discord_pipe.h
#include "discord_pipe.h"
#include <stdio.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static HANDLE pipe = INVALID_HANDLE_VALUE;

bool discord_open(int first) {
    if (pipe != INVALID_HANDLE_VALUE) return true;
    for (int i = first < 0 ? 0 : first; i < 10; i++) {
        wchar_t name[40];
        swprintf(name, 40, L"\\\\.\\pipe\\discord-ipc-%d", i);
        pipe = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);   // never waits for a busy one
        if (pipe != INVALID_HANDLE_VALUE) return true;
    }
    return false;
}

int discord_read(uint8_t *out, int room) {
    DWORD there = 0, got = 0;
    if (pipe == INVALID_HANDLE_VALUE || !PeekNamedPipe(pipe, nullptr, 0, nullptr, &there, nullptr)) return -1;
    if (!there) return 0;
    if (!ReadFile(pipe, out, there < (DWORD) room ? there : (DWORD) room, &got, nullptr)) return -1;     // does not wait: it is there
    return (int) got;
}

bool discord_write(const uint8_t *data, int size) {
    DWORD done = 0;
    return pipe != INVALID_HANDLE_VALUE && WriteFile(pipe, data, (DWORD) size, &done, nullptr) && done == (DWORD) size;
}

void discord_close(void) {
    if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
    pipe = INVALID_HANDLE_VALUE;
}

bool discord_register(const char *id, int length) {
    wchar_t exe[MAX_PATH], key[96], line[MAX_PATH + 16];
    if (length < 1 || length > 24) return false;
    int n = swprintf(key, 96, L"Software\\Classes\\discord-");
    for (int i = 0; i < length; i++) {
        if (id[i] < '0' || id[i] > '9') return false;
        key[n++] = (wchar_t) id[i];
    }
    key[n] = 0;
    const DWORD size = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!size || size >= MAX_PATH) return false;
    swprintf(line, MAX_PATH + 16, L"\"%ls\"", exe);
    HKEY top = nullptr, open = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_WRITE, nullptr, &top, nullptr) != ERROR_SUCCESS) return false;
    static const wchar_t title[] = L"URL:Vanilla Deluxe";
    RegSetValueExW(top, nullptr, 0, REG_SZ, (const BYTE *) title, sizeof title);
    RegSetValueExW(top, L"URL Protocol", 0, REG_SZ, (const BYTE *) L"", sizeof(wchar_t));
    bool good = false;
    if (RegCreateKeyExW(top, L"shell\\open\\command", 0, nullptr, 0, KEY_WRITE, nullptr, &open, nullptr) == ERROR_SUCCESS) {
        good = RegSetValueExW(open, nullptr, 0, REG_SZ, (const BYTE *) line, (DWORD) ((wcslen(line) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        RegCloseKey(open);
    }
    RegCloseKey(top);
    return good;
}
