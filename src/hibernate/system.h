// Linux backend: group processes into apps, freeze them via cgroup v2, push their memory to swap.
#pragma once
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace phm {
namespace fs = std::filesystem;

struct AppInfo {
    int root = 0;
    std::string name, group;          // group: our cgroup dir, empty if never frozen
    std::vector<int> pids;
    long ram_kb = 0, swap_kb = 0;
    bool frozen = false, blocked = false;
};
struct Snapshot {
    std::vector<AppInfo> apps;
    long total_kb = 1, avail_kb = 0, swap_total_kb = 0, swap_free_kb = 0;
    std::string message;
    int busy = 0;                     // root pid being worked on
};

inline std::string Read(const std::string& p) {
    std::ifstream f(p); std::stringstream s; s << f.rdbuf(); return s.str();
}
inline bool Write(const std::string& p, const std::string& v) {
    FILE* f = std::fopen(p.c_str(), "w");
    if (!f) return false;
    bool ok = std::fputs(v.c_str(), f) >= 0;
    return (std::fclose(f) == 0) && ok;
}
inline long Field(const std::string& text, const std::string& key) {
    size_t at = text.find("\n" + key);
    if (at == std::string::npos) { if (text.rfind(key, 0) != 0) return 0; at = 0; } else ++at;
    return std::atol(text.c_str() + at + key.size());
}
inline std::string Base() {
    std::string u = std::to_string(getuid());
    return "/sys/fs/cgroup/user.slice/user-" + u + ".slice/user@" + u + ".service";
}

class Hibernator {
public:
    void Start() { run_ = true; worker_ = std::thread([this] { Loop(); }); }
    void Stop() {                      // never leave anything frozen behind
        if (!run_.exchange(false)) return;
        worker_.join();
        for (auto& a : Scan().apps) if (a.frozen) Write(a.group + "/cgroup.freeze", "0");
    }
    ~Hibernator() { Stop(); }
    void Request(int root, bool freeze) { std::lock_guard<std::mutex> l(m_); todo_[root] = freeze; }
    Snapshot Get() { std::lock_guard<std::mutex> l(m_); return snap_; }

private:
    struct Proc { std::string exe, cg; };

    Snapshot Scan() {
        Snapshot s;
        std::string mem = Read("/proc/meminfo");
        s.total_kb = Field(mem, "MemTotal:");
        s.avail_kb = Field(mem, "MemAvailable:");
        s.swap_total_kb = Field(mem, "SwapTotal:");
        s.swap_free_kb = Field(mem, "SwapFree:");

        std::map<int, Proc> procs;
        std::error_code ec;
        for (fs::directory_iterator it("/proc", ec), end; !ec && it != end; it.increment(ec)) {
            int pid = std::atoi(it->path().filename().c_str());
            struct stat st{};
            if (pid <= 1 || stat(it->path().c_str(), &st) != 0 || st.st_uid != getuid()) continue;
            std::error_code e;
            std::string exe = fs::read_symlink(it->path() / "exe", e).filename().string();
            if (e) continue;
            std::string cg = Read(it->path().string() + "/cgroup");
            if (cg.rfind("0::", 0) != 0) continue;
            procs[pid] = {exe, "/sys/fs/cgroup" + cg.substr(3, cg.find('\n') - 3)};
        }
        // Never freeze the desktop, shells, audio, or our own ancestors.
        static const std::set<std::string> kProtected = {
            "systemd", "gnome-shell", "gnome-session-binary", "plasmashell", "kwin_x11", "kwin_wayland",
            "Xorg", "Xwayland", "dbus-daemon", "dbus-broker", "pipewire", "pipewire-pulse", "wireplumber",
            "pulseaudio", "bash", "zsh", "fish", "sh", "sshd", "ibus-daemon",
            "process-hibernation-manager"};
        std::set<int> mine;
        for (int p = getpid(); p > 1 && procs.count(p); ) {
            mine.insert(p);
            std::string st = Read("/proc/" + std::to_string(p) + "/stat");
            p = std::atoi(st.c_str() + st.rfind(')') + 4);
        }
        std::map<std::string, AppInfo> apps;
        for (auto& [pid, pr] : procs) {
            if (mine.count(pid) || kProtected.count(pr.exe)) continue;
            AppInfo& a = apps[pr.exe + "|" + pr.cg];
            if (!a.root) a.root = pid;
            a.group = pr.cg;
            a.name = pr.exe;
            a.pids.push_back(pid);
            std::string roll = Read("/proc/" + std::to_string(pid) + "/smaps_rollup");
            a.ram_kb += Field(roll, "Pss:");
            a.swap_kb += Field(roll, "SwapPss:");
            a.frozen = std::atoi(Read(pr.cg + "/cgroup.freeze").c_str()) == 1;
        }
        for (auto& [key, a] : apps) {
            a.blocked = a.group.rfind(Base() + "/", 0) != 0;
            for (auto& [pid, pr] : procs)
                if (pr.cg == a.group && (mine.count(pid) || kProtected.count(pr.exe))) a.blocked = true;
            for (auto& [k2, o] : apps)
                if (k2 != key && o.group == a.group && o.ram_kb + o.swap_kb > 80 * 1024) a.blocked = true;
        }
        for (auto& [key, a] : apps)
            if (a.ram_kb + a.swap_kb > 80 * 1024 || a.frozen) s.apps.push_back(a);
        std::sort(s.apps.begin(), s.apps.end(), [](const AppInfo& x, const AppInfo& y) {
            return x.ram_kb + x.swap_kb > y.ram_kb + y.swap_kb;
        });
        return s;
    }

    std::string Freeze(const AppInfo& a) {
        if (a.blocked) return a.name + " shares its group with other programs. See the README (\"Shared groups\").";
        const std::string dir = a.group;
        if (!Write(dir + "/cgroup.freeze", "1")) return "Not allowed to freeze " + a.name;
        Write(dir + "/memory.zswap.max", "0");          // send pages to disk, not a RAM cache
        auto now = [&] { return std::atol(Read(dir + "/memory.current").c_str()); };
        const long before = now();
        if (!before) return "Paused " + a.name + ", but its memory cannot be reclaimed";
        long last = before;
        for (int pass = 0; pass < 12 && run_; ++pass) {  // repeat until nothing more moves
            Write(dir + "/memory.reclaim", std::to_string(last));
            const long cur = now();
            const bool stuck = last - cur < (4L << 20);
            last = cur;
            if (stuck) break;
        }
        return "Froze " + a.name + ": released " + std::to_string((before - last) >> 20) + " MB, " +
               std::to_string(last >> 20) + " MB still in RAM";
    }

    void Loop() {
        std::string message;
        while (run_) {
            Snapshot s = Scan();
            std::map<int, bool> todo;
            { std::lock_guard<std::mutex> l(m_); todo.swap(todo_); s.message = message; snap_ = s; }
            for (auto& [root, freeze] : todo)
                for (auto& a : s.apps) {
                    if (a.root != root || !run_) continue;
                    { std::lock_guard<std::mutex> l(m_); snap_.busy = root; }
                    if (freeze) message = Freeze(a);
                    else {
                        Write(a.group + "/memory.zswap.max", "max");
                        message = Write(a.group + "/cgroup.freeze", "0") ? "Unfroze " + a.name : "Could not unfreeze " + a.name;
                    }
                }
            if (todo.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(700));
        }
    }

    std::thread worker_;
    std::atomic<bool> run_{false};
    std::mutex m_;
    std::map<int, bool> todo_;
    Snapshot snap_;
};
}  // namespace phm
