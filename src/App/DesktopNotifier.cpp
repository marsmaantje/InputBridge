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

void DesktopNotifier::SetAppIcon(const unsigned char*, int) {}
void DesktopNotifier::Shutdown() {}

#elif defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace {
constexpr const char*   kTag          = "Notifier";
constexpr UINT          kWakeMessage  = WM_APP + 1; // the queue has something
constexpr UINT          kStopMessage  = WM_APP + 2; // shut down
constexpr UINT          kTrayCallback = WM_APP + 3; // required by the icon, not used
constexpr UINT_PTR      kIdleTimer    = 1;
constexpr UINT          kIdleMs       = 10000;      // how long the icon stays after the last notification
constexpr std::size_t   kMaxQueued    = 8;          // a burst of connects does not pile up
constexpr std::size_t   kTitleChars   = 63;         // NOTIFYICONDATAW::szInfoTitle holds 64
constexpr std::size_t   kBodyChars    = 255;        // NOTIFYICONDATAW::szInfo holds 256

struct Job {
    std::wstring title, body;
};

// UTF-8 to UTF-16, cut to `maxChars` without leaving half of a surrogate pair.
std::wstring Widen(const std::string& utf8, std::size_t maxChars) {
    if (utf8.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring wide(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), n);
    if (wide.size() > maxChars) {
        wide.resize(maxChars);
        if (!wide.empty() && wide.back() >= 0xD800 && wide.back() <= 0xDBFF) wide.pop_back();
    }
    return wide;
}

// Copies up to `maxChars` of `src` into a fixed wchar_t buffer, always terminated.
template <std::size_t N>
void CopyWide(wchar_t (&dst)[N], const std::wstring& src, std::size_t maxChars) {
    const std::size_t n = std::min({src.size(), maxChars, N - 1});
    std::copy_n(src.begin(), n, dst);
    dst[n] = L'\0';
}

// RGBA (straight alpha) to an HICON. The caller destroys it.
HICON MakeIcon(const std::vector<unsigned char>& rgba, int size) {
    if (rgba.size() != static_cast<std::size_t>(size) * size * 4) return nullptr;
    BITMAPINFO bi{};
    bi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth       = size;
    bi.bmiHeader.biHeight      = -size; // top-down
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    HICON icon = nullptr;
    if (color && bits && mask) {
        auto* dst = static_cast<unsigned char*>(bits);
        for (std::size_t i = 0; i < rgba.size(); i += 4) { // RGBA to BGRA
            dst[i + 0] = rgba[i + 2];
            dst[i + 1] = rgba[i + 1];
            dst[i + 2] = rgba[i + 0];
            dst[i + 3] = rgba[i + 3];
        }
        ICONINFO info{};
        info.fIcon    = TRUE;
        info.hbmColor = color;
        info.hbmMask  = mask;
        icon = CreateIconIndirect(&info);
    }
    if (color) DeleteObject(color);
    if (mask) DeleteObject(mask);
    return icon;
}

// All state belongs to one worker thread; the other threads only touch the queue.
class Worker {
  public:
    static Worker& Get() {
        static Worker worker;
        return worker;
    }

    void SetIcon(const unsigned char* rgba, int size) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!rgba || size <= 0) return;
        m_iconPixels.assign(rgba, rgba + static_cast<std::size_t>(size) * size * 4);
        m_iconSize = size;
    }

    void Push(Job job) {
        HWND wake = nullptr;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_stopping) return;
            if (!m_thread.joinable()) m_thread = std::thread([this] { Run(); });
            if (m_queue.size() >= kMaxQueued) m_queue.pop_front();
            m_queue.push_back(std::move(job));
            wake = m_hwnd; // null until the worker has made its window; it drains the queue then
        }
        if (wake) PostMessageW(wake, kWakeMessage, 0, 0);
    }

    void Stop() {
        HWND wake = nullptr;
        std::thread thread;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_stopping = true;
            wake = m_hwnd;
            thread = std::move(m_thread);
        }
        if (!thread.joinable()) return;
        // A worker that has not made its window yet checks m_stopping right after.
        if (wake) PostMessageW(wake, kStopMessage, 0, 0);
        thread.join();
    }

  private:
    Worker() = default;

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        Worker* self = reinterpret_cast<Worker*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self) {
            switch (msg) {
            case kWakeMessage: self->Drain(); return 0;
            case kStopMessage: DestroyWindow(hwnd); return 0;
            case WM_TIMER:
                if (wp == kIdleTimer) self->RemoveIcon();
                return 0;
            case WM_DESTROY: PostQuitMessage(0); return 0;
            default: break;
            }
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    }

    void Run() {
        WNDCLASSW wc{};
        wc.lpfnWndProc   = &Worker::WndProc;
        wc.hInstance     = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"InputBridgeNotifier";
        RegisterClassW(&wc); // fails harmlessly when it already exists

        HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"InputBridge notifications", 0, 0, 0, 0, 0,
                                    HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
        if (!hwnd) {
            LOG_WARN(kTag, "Could not create the notification window");
            std::lock_guard<std::mutex> lock(m_mutex);
            m_queue.clear();
            m_stopping = true;
            return;
        }
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        bool stopping = false;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_hwnd   = hwnd;
            stopping = m_stopping;
            if (m_iconSize > 0) m_hicon = MakeIcon(m_iconPixels, m_iconSize);
        }
        if (stopping) {
            DestroyWindow(hwnd);
        } else {
            Drain(); // anything pushed before the window existed
        }

        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        RemoveIcon();
        if (m_hicon) DestroyIcon(m_hicon);
        m_hicon = nullptr;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_hwnd = nullptr;
    }

    NOTIFYICONDATAW Base() const {
        NOTIFYICONDATAW nid{};
        nid.cbSize           = sizeof(nid);
        nid.hWnd             = m_hwnd;
        nid.uID              = 1;
        nid.uCallbackMessage = kTrayCallback;
        return nid;
    }

    void Drain() {
        for (;;) {
            Job job;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (m_queue.empty()) return;
                job = std::move(m_queue.front());
                m_queue.pop_front();
            }
            Show(job);
        }
    }

    void Show(const Job& job) {
        NOTIFYICONDATAW nid = Base();
        nid.uFlags = NIF_INFO;
        CopyWide(nid.szInfoTitle, job.title, kTitleChars);
        CopyWide(nid.szInfo, job.body, kBodyChars);
        nid.dwInfoFlags = NIIF_NOSOUND | NIIF_INFO;
        if (m_hicon) {
            nid.dwInfoFlags = NIIF_USER | NIIF_LARGE_ICON | NIIF_NOSOUND;
            nid.hBalloonIcon = m_hicon;
        }

        // An icon that is not there (first use, or Explorer was restarted) is added first.
        if (!m_added || !Shell_NotifyIconW(NIM_MODIFY, &nid)) {
            if (!AddIcon()) {
                LOG_WARN(kTag, "Shell_NotifyIcon failed: no notification was shown");
                return;
            }
            if (!Shell_NotifyIconW(NIM_MODIFY, &nid)) {
                LOG_WARN(kTag, "Shell_NotifyIcon failed: no notification was shown");
                return;
            }
        }
        SetTimer(m_hwnd, kIdleTimer, kIdleMs, nullptr); // restarts the countdown
    }

    bool AddIcon() {
        NOTIFYICONDATAW nid = Base();
        nid.uFlags = NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
        if (m_hicon) {
            nid.uFlags |= NIF_ICON;
            nid.hIcon = m_hicon;
        }
        CopyWide(nid.szTip, L"InputBridge", 127);
        m_added = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
        if (m_added) {
            nid.uVersion = NOTIFYICON_VERSION_4;
            Shell_NotifyIconW(NIM_SETVERSION, &nid);
        }
        return m_added;
    }

    void RemoveIcon() {
        if (m_hwnd) KillTimer(m_hwnd, kIdleTimer);
        if (!m_added) return;
        NOTIFYICONDATAW nid = Base();
        Shell_NotifyIconW(NIM_DELETE, &nid);
        m_added = false;
    }

    std::mutex            m_mutex;
    std::thread           m_thread;
    std::deque<Job>       m_queue;
    HWND                  m_hwnd     = nullptr; // set by the worker, read under m_mutex
    bool                  m_stopping = false;
    std::vector<unsigned char> m_iconPixels;
    int                   m_iconSize = 0;
    // Worker thread only:
    HICON                 m_hicon    = nullptr;
    bool                  m_added    = false;
};
} // namespace

bool DesktopNotifier::Send(const std::string& title, const std::string& body, const std::string&) {
    // Returns at once: the worker thread talks to the shell.
    Worker::Get().Push({Widen(title.empty() ? "InputBridge" : title, kTitleChars), Widen(body, kBodyChars)});
    return true;
}

void DesktopNotifier::SetAppIcon(const unsigned char* rgba, int size) { Worker::Get().SetIcon(rgba, size); }
void DesktopNotifier::Shutdown() { Worker::Get().Stop(); }

#else

bool DesktopNotifier::Send(const std::string&, const std::string&, const std::string&) { return false; }
void DesktopNotifier::SetAppIcon(const unsigned char*, int) {}
void DesktopNotifier::Shutdown() {}

#endif
