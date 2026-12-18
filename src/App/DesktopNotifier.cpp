#include "DesktopNotifier.h"

#include "App/Log.h"

#ifdef __linux__

#include <fcntl.h>
#include <cerrno>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <thread>
#include <vector>

extern char** environ;

namespace {
constexpr const char* kTag = "Notifier";

// Runs `args` (args[0] is looked up in PATH) with output discarded. True when it
// started and exited with 0.
bool Run(const std::vector<std::string>& args) {
    std::vector<char*> argv;
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", O_WRONLY, 0);

    pid_t pid = 0;
    const int rc = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    if (rc != 0) return false; // not installed

    int status = 0;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return false;
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

void Deliver(const std::string& title, const std::string& body, const std::string& icon) {
    // Notify(app_name, replaces_id, icon, summary, body, actions, hints, timeout_ms)
    // Every argument is typed (`@u`, `@as`, ...): without a type gdbus guesses from
    // the text when it cannot introspect the service, and reads "[]" as a string.
    const bool shown = Run({"gdbus", "call", "--session", "--timeout", "3",
                            "--dest", "org.freedesktop.Notifications",
                            "--object-path", "/org/freedesktop/Notifications",
                            "--method", "org.freedesktop.Notifications.Notify",
                            "@s 'InputBridge'", "@u 0", "@s " + DesktopNotifier::QuoteGVariantString(icon),
                            "@s " + DesktopNotifier::QuoteGVariantString(title),
                            "@s " + DesktopNotifier::QuoteGVariantString(body),
                            "@as []", "@a{sv} {}", "@i 5000"}) ||
                       Run({"notify-send", "--app-name=InputBridge", "--icon=" + icon,
                            "--expire-time=5000", "--", title, body});
    if (!shown) LOG_WARN(kTag, "No notification was shown: neither gdbus nor notify-send worked");
}
} // namespace

bool DesktopNotifier::Send(const std::string& title, const std::string& body, const std::string& icon) {
    // The helper may take a moment (D-Bus activation): never wait for it in the frame loop.
    std::thread([title, body, icon] { Deliver(title, body, icon); }).detach();
    return true;
}

#else

bool DesktopNotifier::Send(const std::string&, const std::string&, const std::string&) { return false; }

#endif
