#include <mach-o/dyld.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>

#ifndef VERSION
#define VERSION "0"
#endif

static int ask_helper(char *exe, char *verb) {
    char helper[2048];
    char *args[] = {helper, verb, NULL};
    char **env = NULL;
    pid_t child = 0;
    int status = 0;
    extern char **environ;
    env = environ;
    *strrchr(exe, '/') = 0;
    snprintf(helper, sizeof(helper), "%s/vein-update", exe);
    if (posix_spawn(&child, helper, NULL, NULL, args, env) != 0) return 3;
    waitpid(child, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : 4;
}

static int leave_note(char *exe) {
    char note[2048];
    snprintf(note, sizeof(note), "%s", exe);
    for (int i = 0; i < 4; i++) *strrchr(note, '/') = 0;
    strcat(note, "/opened");
    FILE *out = fopen(note, "w");
    if (!out) return 5;
    fputs(VERSION, out);
    return fclose(out);
}

int main(int argc, char **argv) {
    char exe[1024];
    uint32_t size = sizeof(exe);
    if (_NSGetExecutablePath(exe, &size) != 0) return 6;
    return argc > 1 ? ask_helper(exe, argv[1]) : leave_note(exe);
}
