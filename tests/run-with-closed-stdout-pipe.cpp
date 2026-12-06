#include <csignal>
#include <cstdio>
#include <unistd.h>

int main() {
    // The launched program must see SIGPIPE even if the test runner ignores or blocks it.
    sigset_t signals{};
    if (std::signal(SIGPIPE, SIG_DFL) == SIG_ERR || sigemptyset(&signals) == -1 || sigaddset(&signals, SIGPIPE) == -1 || sigprocmask(SIG_UNBLOCK, &signals, nullptr) == -1) {
        std::perror("Reset SIGPIPE");
        return 2;
    }

    // Close the only read end before exec so the first write always hits a broken pipe.
    int pipeFds[2]{};
    if (pipe(pipeFds) == -1 || close(pipeFds[0]) == -1 || dup2(pipeFds[1], STDOUT_FILENO) == -1 || (pipeFds[1] != STDOUT_FILENO && close(pipeFds[1]) == -1)) {
        std::perror("Set up closed stdout pipe");
        return 2;
    }

    execl(HYPRHEIC_TEST_INSPECTOR_PATH, HYPRHEIC_TEST_INSPECTOR_PATH, HYPRHEIC_TEST_INSPECTOR_FIXTURE, static_cast<char*>(nullptr));
    std::perror("Launch inspector");
    return 2;
}
