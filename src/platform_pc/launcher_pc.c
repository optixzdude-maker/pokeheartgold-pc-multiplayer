/*
 * launcher_pc.c - "Pokemon HeartGold Fullscreen": starts the game that lies next
 * to it as its fullscreen edition, with the arguments it was given itself. A
 * program of its own, without the game's code: saves, mods, config.ini and
 * expansion.pak are those of the game.
 */
#define OPTION "--fullscreen-edition"

#ifdef _WIN32

#include <windows.h>

#define WIDE_(text) L##text
#define WIDE(text) WIDE_(text)
#define LONGEST 32767         /* of a command line */

/* What follows the program's own name on its command line. */
static const wchar_t *arguments(void) {
    const wchar_t *p = GetCommandLineW();
    if (*p == L'"') {
        for (p++; *p != 0 && *p != L'"'; p++) {}
        p += *p != 0;
    } else {
        while (*p != 0 && *p != L' ' && *p != L'\t') p++;
    }
    while (*p == L' ' || *p == L'\t') p++;
    return p;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE before, LPSTR command, int show) {
    static wchar_t s_game[LONGEST + 1], s_line[LONGEST + 1];
    const wchar_t *const name = WIDE(PHG_GAME_EXE) L".exe", *const rest = arguments();
    (void)instance, (void)before, (void)command, (void)show;
    DWORD n = GetModuleFileNameW(NULL, s_game, LONGEST);
    while (n > 0 && s_game[n - 1] != L'\\' && s_game[n - 1] != L'/') {
        n--;
    }
    if (n + lstrlenW(name) + lstrlenW(rest) + 40 < LONGEST) {
        STARTUPINFOW start = { .cb = sizeof start };
        PROCESS_INFORMATION game;
        lstrcpyW(s_game + n, name);
        lstrcpyW(s_line, L"\"");
        lstrcatW(s_line, s_game);
        lstrcatW(s_line, L"\" " WIDE(OPTION) L" ");
        lstrcatW(s_line, rest);
        /* the game has a console for its log; it is not wanted in front of the picture */
        if (CreateProcessW(s_game, s_line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &start, &game)) {
            AllowSetForegroundWindow(game.dwProcessId);
            CloseHandle(game.hThread);
            CloseHandle(game.hProcess);
            return 0;
        }
    }
    MessageBoxW(NULL, L"The game could not be started: " WIDE(PHG_GAME_EXE) L".exe must be in the same folder as this program.",
        WIDE(PHG_GAME_TITLE), MB_OK | MB_ICONERROR);
    return 1;
}

#else

#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
    static char s_self[PATH_MAX], s_game[PATH_MAX + 64];
    char **with = calloc((size_t)argc + 2, sizeof *with);
    ssize_t n = readlink("/proc/self/exe", s_self, sizeof s_self - 1);
    if (with == NULL || n <= 0) {
        return 1;
    }
    snprintf(s_game, sizeof s_game, "%s/" PHG_GAME_EXE, dirname(s_self));
    with[0] = s_game;
    with[1] = OPTION;
    for (int i = 1; i < argc; i++) {
        with[i + 1] = argv[i];
    }
    execv(s_game, with);
    fprintf(stderr, PHG_GAME_TITLE ": %s cannot be started; it must be next to this program\n", s_game);
    return 1;
}

#endif
