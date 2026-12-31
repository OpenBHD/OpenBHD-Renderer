#include <windows.h>
#include <cstdlib>

// The worker lives in the matching 64-bit DXVK build, never in the game.
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    wchar_t path[MAX_PATH];
    auto n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH || n < 4)
        return 3;
    wcscpy(path + n - 3, L"dll");
    auto dll = LoadLibraryW(path);
    if (!dll)
        return 4;
    using Run = int (*)(DWORD, uintptr_t);
    auto run = reinterpret_cast<Run>(GetProcAddress(dll, "BhdWorker"));
    return run ? run(strtoul(argv[1], nullptr, 10), strtoull(argv[2], nullptr, 10)) : 5;
}
