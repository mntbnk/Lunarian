// Thin executable entry point forwarding to ff4_recomp_host.
int ff4_runner_main(int argc, char **argv);

int main(int argc, char **argv) {
    return ff4_runner_main(argc, argv);
}
