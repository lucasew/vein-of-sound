int vein_update_cmd(const char *verb);

int main(int argc, const char **argv) {
    if (argc != 2 || !argv || !argv[1]) return 2;
    return vein_update_cmd(argv[1]);
}
