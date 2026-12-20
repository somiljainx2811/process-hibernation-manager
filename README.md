<div align="center">

<img src="assets/banner.svg" alt="Process Hibernation Manager: freeze idle apps and get their RAM back" width="100%">

<br>

<img src="https://img.shields.io/badge/C%2B%2B-17-5468F0?style=for-the-badge&logo=cplusplus&logoColor=white&labelColor=1A1C23" alt="C++17">
<img src="https://img.shields.io/badge/WebGPU-wgpu--native-5468F0?style=for-the-badge&logo=webgpu&logoColor=white&labelColor=1A1C23" alt="WebGPU via wgpu-native">
<img src="https://img.shields.io/badge/Backend-cgroup_v2-73D1FA?style=for-the-badge&logo=linux&logoColor=white&labelColor=1A1C23" alt="cgroup v2">
<img src="https://img.shields.io/badge/Platform-Linux-F5A525?style=for-the-badge&logo=linux&logoColor=white&labelColor=1A1C23" alt="Linux">
<img src="https://img.shields.io/badge/Root-not_required-3ED68C?style=for-the-badge&labelColor=1A1C23" alt="Root not required">
<img src="https://img.shields.io/badge/Privacy-no_network_code-3ED68C?style=for-the-badge&labelColor=1A1C23" alt="No network code">
<img src="https://img.shields.io/badge/%C2%A9-All_rights_reserved-F5606B?style=for-the-badge&labelColor=1A1C23" alt="All rights reserved">

<br><br>

<img src="assets/typing.svg" alt="Freeze idle apps and give their RAM back. One click. No root. No daemon. Just cgroup v2." width="900">

<br>

<b>
<a href="#why">Why</a> &nbsp;·&nbsp;
<a href="#features">Features</a> &nbsp;·&nbsp;
<a href="#how-it-works">How it works</a> &nbsp;·&nbsp;
<a href="#interface">Interface</a> &nbsp;·&nbsp;
<a href="#quick-start">Quick start</a> &nbsp;·&nbsp;
<a href="#configuration">Configuration</a> &nbsp;·&nbsp;
<a href="#safety">Safety</a> &nbsp;·&nbsp;
<a href="#privacy">Privacy</a> &nbsp;·&nbsp;
<a href="#troubleshooting">Troubleshooting</a> &nbsp;·&nbsp;
<a href="#faq">FAQ</a>
</b>

<br><br>

<img src="assets/divider.svg" alt="" width="80%">

<br>

<img src="assets/stats.svg" alt="700 millisecond scan interval, 80 MB minimum app size, 12 reclaim passes, Linux 5.19 or newer, no root needed" width="900">

</div>

<br>

**Process Hibernation Manager** is a small native desktop tool for Linux that hibernates the applications you
are not using. It lists the programs running in your session together with their real memory footprint. One
click freezes **every process of an app at once** with the kernel's cgroup v2 freezer, then asks the kernel to
move that app's memory out to **swap**. The RAM is free for whatever you do next, and when you unfreeze the app
it carries on exactly where it stopped: windows, documents and unsaved work are untouched.

> **No root, no daemon, no kernel module.** It runs as you, and talks only to files the kernel already
> exposes under `/proc` and `/sys/fs/cgroup`.

It is a native C++17 application: a GLFW window, a [wgpu-native](https://github.com/gfx-rs/wgpu-native)
(Vulkan) renderer that draws its own interface, and nothing else. There is no UI toolkit, no database and no
configuration file.

<a id="why"></a>

## Why Process Hibernation Manager?

Browsers, editors, chat clients and IDEs keep gigabytes resident long after you stop looking at them. Closing
them loses your place; leaving them open starves the app you actually care about, and the kernel only swaps
their memory out *eventually*, when it is already under pressure. Process Hibernation Manager lets you make that
decision on purpose, per app, and undo it just as fast.

<table>
<tr>
<td width="25%" valign="top">

### Reversible
Freezing is a pause, not a kill. Unfreeze and the app resumes with all its state. Everything thaws when you quit the manager.

</td>
<td width="25%" valign="top">

### Actually frees RAM
Pausing alone would not release memory. The manager also reclaims the app's pages to swap and reports how many MB moved.

</td>
<td width="25%" valign="top">

### Safe by default
The desktop shell, audio, shells, `sshd` and the manager itself are never listed as freezable.

</td>
<td width="25%" valign="top">

### Unprivileged
Uses the cgroup subtree systemd already delegates to your user. No `sudo`, no setuid helper, no background service.

</td>
</tr>
</table>

<a id="features"></a>

## Features

### A live picture of your memory

The header shows available RAM, total RAM and free swap. Below it, the **memory tank** splits the machine into
what is in use (indigo) and what frozen apps now keep in swap (ice blue), so the effect of a freeze is visible
the moment it finishes. The list shows every app of your session using more than **80 MB** (RAM + swap), largest
first, plus every app that is currently frozen whatever its size.

| Column | Meaning |
| --- | --- |
| **Name** | The executable name; all processes with the same executable in the same cgroup count as one app |
| **State** | `Running`, `Working` (a freeze or thaw is in progress), `Frozen`, or `Shared group, cannot freeze` |
| **Processes** | How many processes belong to the app |
| **RAM / swap** | Proportional set size (PSS) and swap PSS summed over the app. PSS divides shared pages fairly between processes, so totals are not double counted |

### Freeze and thaw, one app or many

- **Freeze / Unfreeze** buttons on every row.
- **Click a row** to select it; select several and press **Freeze N selected** to hibernate them together.
- **Unfreeze all** appears whenever anything is frozen (<kbd>Ctrl</kbd>+<kbd>R</kbd> does the same).
- A frost animation sweeps across a row as it freezes. Light and dark themes blend smoothly (<kbd>Ctrl</kbd>+<kbd>T</kbd>).

### Memory is pushed to disk, not recompressed

After pausing an app the manager sets `memory.zswap.max` to `0` for that cgroup, so its pages go to the **swap
device** rather than into zswap's compressed cache in RAM (which would free far less). It then calls
`memory.reclaim` repeatedly, up to **12 passes**, and stops as soon as a pass moves less than **4 MB**. The
status line reports the result, for example `Froze firefox: released 1843 MB, 212 MB still in RAM`.
Unfreezing restores the zswap setting and lets the app resume; its pages are faulted back in on demand.

### Safety rails

See [Safety](#safety). In short: protected processes are never touched, apps that share a cgroup with something
unfreezable are refused, and nothing stays frozen when you quit.

<a id="how-it-works"></a>

## How it works

<div align="center">
<img src="assets/flow.svg" alt="Animated pipeline: scan /proc, group processes into apps, freeze with cgroup.freeze, reclaim memory to swap, with the UI thread exchanging snapshots and requests with the worker thread" width="100%">
</div>

### The idea: let the kernel do the hard part

A frozen cgroup is stopped by the kernel itself: its processes stay alive but are never scheduled until the
group is thawed (a signal sent meanwhile is simply delivered afterwards). That makes their memory *cold by definition*, so asking the
kernel to reclaim it is both safe and effective. The manager is just a careful front-end for three kernel
interfaces:

| Interface | Used for |
| --- | --- |
| `/proc/<pid>/{exe,cgroup,smaps_rollup,stat}` and `/proc/meminfo` | Discover your processes, group them into apps, measure RAM and swap |
| `cgroup.freeze` | Pause (`1`) and resume (`0`) every process in an app's cgroup together |
| `memory.reclaim`, `memory.zswap.max`, `memory.current` | Push the paused app's memory to swap and measure how much moved |

Two threads keep the interface smooth. A **worker thread** rescans the system every 700 ms and performs freeze
and thaw requests; the **UI thread** only reads the latest snapshot each frame, so a slow reclaim never makes the
window stutter.

```mermaid
flowchart LR
  U([You]) -->|click, keys| UI
  subgraph APP["Process Hibernation Manager - native C++17"]
    direction TB
    UI["UI thread<br/>GLFW + wgpu-native"]
    W["Worker thread<br/>scan, group, freeze, reclaim"]
    UI -->|requests| W
    W -->|snapshot| UI
  end
  W -->|read| PROC[("/proc, /proc/meminfo")]
  W -->|write| CG[("cgroup v2 files<br/>cgroup.freeze, memory.reclaim")]
  CG --> K["Linux kernel"]
  K --> SWAP[("swap device")]
```

<details>
<summary><b>What happens when you press Freeze (sequence diagram)</b></summary>
<br>

```mermaid
sequenceDiagram
  autonumber
  actor U as You
  participant UI as UI thread
  participant W as Worker thread
  participant K as Linux kernel
  U->>UI: click Freeze on an app
  UI->>W: request freeze for that app
  W->>K: write 1 to cgroup.freeze
  W->>K: write 0 to memory.zswap.max
  loop up to 12 passes, until a pass moves under 4 MB
    W->>K: write byte count to memory.reclaim
    K-->>W: memory.current shrinks
  end
  W-->>UI: next snapshot plus a status message
  UI-->>U: row turns ice blue, message shown
```

</details>

<details>
<summary><b>The life of an app (state diagram)</b></summary>
<br>

```mermaid
stateDiagram-v2
  direction LR
  [*] --> Running
  Running --> Frozen : Freeze
  Frozen --> Reclaiming : push memory to swap
  Reclaiming --> Frozen : nothing more moves
  Frozen --> Running : Unfreeze
  Frozen --> Running : Unfreeze all or quit
```

</details>

<details>
<summary><b>How processes become "apps"</b></summary>
<br>

1. Every process owned by your user whose cgroup is on the unified (v2) hierarchy is read from `/proc`.
2. Processes are keyed by **executable name + cgroup path**; each key is one row.
3. The manager's own process and its ancestors (typically the terminal you started it from) are excluded,
   as is anything on the [protected list](#safety).
4. An app is shown if its RAM + swap is above 80 MB, or if it is already frozen.
5. An app is marked **blocked** (cannot freeze) if its cgroup is outside your `user@UID.service` subtree, or if
   the same cgroup also holds a protected process, the manager itself, or another large app. Freezing is
   per-cgroup, so freezing such an app would freeze its neighbours too.

</details>

<a id="interface"></a>

## Interface

<div align="center">
<img src="assets/preview.svg" alt="Illustration of the main window: header with memory tank, a list of apps with frozen rows highlighted in ice blue, and Unfreeze all / Freeze selected buttons" width="900">
</div>

> The image above is an illustration drawn from the real layout and palette. To show your own, save a
> screenshot in [`docs/screenshots/`](docs/screenshots/) and point the `<img>` above at it.

<a id="quick-start"></a>

## Quick start

**Requirements**

| | Minimum | Notes |
| --- | --- | --- |
| **OS** | Linux x86_64 with **cgroup v2** and a **systemd user session** | Fedora, Ubuntu 22.04+ and Arch use this by default |
| **Kernel** | 5.19 or newer | `memory.reclaim` and `memory.zswap.max` were added in 5.19. Older kernels can still freeze, but memory will not be released |
| **Swap** | Enabled, with free space | Swap is where the memory goes. With no swap, freezing still works but little RAM is released |
| **GPU** | A Vulkan driver | The renderer uses wgpu-native on Vulkan. Integrated graphics are fine |
| **Display** | X11 or Wayland (via XWayland) | Native Wayland is an optional build flag |
| **Build tools** | CMake 3.20+, a C++17 compiler, git | Dependencies are downloaded automatically on first configure |

**Check your system once**

```bash
stat -fc %T /sys/fs/cgroup                    # expect: cgroup2fs
uname -r                                      # expect: 5.19 or newer
swapon --show                                 # expect: at least one swap device
cat /sys/fs/cgroup/user.slice/user-$(id -u).slice/user@$(id -u).service/cgroup.controllers
                                              # expect: the list contains "memory"
```

> **Prefer a prebuilt binary?** Download the latest `process-hibernation-manager-*-linux-x86_64.tar.gz` from the
> repository's **Releases** page, verify it with the included `.sha256` file, extract it and run the binary. You
> still need the runtime requirements above. Otherwise build from source:

### 1 · Install build dependencies

```bash
# Fedora
sudo dnf install cmake gcc-c++ git vulkan-loader \
  libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel libxkbcommon-devel

# Debian / Ubuntu
sudo apt install cmake g++ git libvulkan1 \
  libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libxkbcommon-dev
```

### 2 · Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

The first configure downloads GLFW 3.4, a prebuilt wgpu-native, `stb` and `nlohmann/json`. Later builds are
offline.

### 3 · Run

```bash
./build/process-hibernation-manager
```

Click **Freeze** on an app you are not using. Press <kbd>Ctrl</kbd>+<kbd>R</kbd> (or **Unfreeze all**) to bring
everything back.

> **Tip: launch apps from your desktop's launcher.** GNOME, KDE and most other desktop environments start each
> launched application in its own cgroup scope, which is exactly what makes it freezable. Programs started from a terminal share the
> terminal's group; see [Shared groups](#shared-groups).

<a id="configuration"></a>

## Configuration

Process Hibernation Manager has no config file and does not write any file of its own. Everything below is
build-time or keyboard-driven.

### Build options

| CMake option | Default | Effect |
| --- | --- | --- |
| `CMAKE_BUILD_TYPE` | `Release` | Standard CMake build type |
| `PHM_GLFW_WAYLAND` | `OFF` | Build GLFW's native Wayland backend (needs `wayland-scanner` and `wayland-protocols`). The default X11 backend also runs under XWayland |
| `PHM_DEPS_DIR` | *(empty)* | Folder with pre-downloaded `wgpu/` (`include/` + `lib/`), `stb/` and `json/` for fully offline builds |
| `PHM_WGPU_VERSION` | `v25.0.2.2` | wgpu-native release the sources were written against |

### Keyboard and mouse

| Input | Action |
| --- | --- |
| Click a row | Select / deselect it |
| **Freeze** / **Unfreeze** button | Act on that one app |
| **Freeze N selected** | Freeze every selected app |
| **Unfreeze all** or <kbd>Ctrl</kbd>+<kbd>R</kbd> | Thaw everything that is frozen |
| <kbd>Esc</kbd> | Clear the selection |
| <kbd>Ctrl</kbd>+<kbd>T</kbd> or **Light / Dark mode** | Toggle theme |
| Mouse wheel | Scroll the list |

<details>
<summary><b>Fonts (none are bundled)</b></summary>
<br>

The repository ships **no font files**; text is drawn with fonts that are already on your system. At start-up
the renderer looks in `/usr/share/fonts`, `/usr/local/share/fonts`, `~/.local/share/fonts`, `~/.fonts` and
`$XDG_DATA_HOME/fonts`, and picks the first of these it finds:

| Role | Preferred, then fallbacks |
| --- | --- |
| Regular | `Inter-Regular.ttf`, `NotoSans-Regular.ttf`, `DejaVuSans.ttf`, `LiberationSans-Regular.ttf` |
| Bold | `Inter-SemiBold.ttf`, `Inter-Bold.ttf`, `NotoSans-Bold.ttf`, `DejaVuSans-Bold.ttf`, `LiberationSans-Bold.ttf` |
| Monospace | `JetBrainsMono-Regular.ttf`, `DejaVuSansMono.ttf`, `NotoSansMono-Regular.ttf`, `LiberationMono-Regular.ttf` |
| CJK (lazy, only for glyphs that need it) | `NotoSansCJK-Regular.ttc` and the Noto Sans JP / SC files |

Nearly every distribution already has DejaVu or Liberation installed, so there is usually nothing to do. For
the intended look, copy static `Inter-Regular.ttf`, `Inter-SemiBold.ttf` and `JetBrainsMono-Regular.ttf` into
`~/.local/share/fonts/`. Use **static** fonts: a variable font renders as its thinnest weight (check with
`fc-scan --format '%{variable}\n' file.ttf`; `True` means variable). If no usable font is found, the app falls
back to a built-in ASCII bitmap font and still works, just blockier. Process names containing CJK characters
show correctly only when a CJK font is installed; otherwise they appear as `?`.

</details>

<a id="safety"></a>

## Safety

- **Nothing stays frozen behind.** On a normal exit the manager thaws every app that is frozen.
- **Protected processes are never listed as freezable:** `systemd`, `gnome-shell`, `gnome-session-binary`,
  `plasmashell`, `kwin_x11`, `kwin_wayland`, `Xorg`, `Xwayland`, `dbus-daemon`, `dbus-broker`, `pipewire`,
  `pipewire-pulse`, `wireplumber`, `pulseaudio`, `bash`, `zsh`, `fish`, `sh`, `sshd`, `ibus-daemon`, and the
  manager itself (plus the chain of processes that launched it).
- **Only your own processes.** It reads and writes nothing for other users, and only inside your
  `user@UID.service` cgroup subtree.
- **Neighbours are protected too.** An app that shares its cgroup with a protected process, with the manager,
  or with another large app is shown as `Shared group, cannot freeze` instead of freezing them together.
- **No process is killed or signalled.** Freezing uses the cgroup freezer, not `SIGSTOP`, so the app is not
  asked and cannot refuse.

**Know the trade-offs.** A frozen app does nothing: no downloads, no sync, no calls, no timers, no audio.
Network connections held open by a frozen app may be dropped by the server while it sleeps. After thawing, the
first interaction can be slower than usual because the app's pages are read back from swap on demand. Freeze
what you are genuinely not using.

<a id="shared-groups"></a>

<details>
<summary><b>Shared groups, explained</b></summary>
<br>

The freezer works on whole cgroups, not single processes. Two situations make an app share a group with
something else:

- **It was started from a terminal.** The shell, and everything started from it, live in the terminal's
  scope, and the shell is protected. Start the app from your launcher instead, or give it its own scope:

  ```bash
  systemd-run --user --scope <command>
  ```

- **Several large programs run in one group**, for example two big apps from the same launcher entry. Each is
  marked blocked because freezing one would freeze the other.

Apps outside your user session subtree (system services) are always blocked.

</details>

<details>
<summary><b>Recovering if the manager is killed while apps are frozen</b></summary>
<br>

If the manager is terminated abruptly (`SIGKILL` or a crash) it cannot thaw what it froze. Frozen apps stay frozen, which is harmless but confusing. Just start the manager again: frozen apps are
always listed regardless of size, so **Unfreeze all** restores them. To do it by hand, find the app's group with
`cat /proc/<pid>/cgroup` and run:

```bash
echo 0 > /sys/fs/cgroup/<that cgroup path>/cgroup.freeze
```

`cgroup.events` in the same folder shows `frozen 1` while the group is frozen.

</details>

<a id="privacy"></a>

## Privacy

- **Local by design.** The program contains no networking code and makes no connections. It reads `/proc` and
  writes cgroup control files, and that is all.
- **No account, no telemetry, no logs of your apps.** Nothing is written to disk by the manager itself.
- **You own your system.** Every action is a plain write to a documented kernel file that you can reproduce
  by hand.
- The only network use is the one-time download of build dependencies during `cmake` configure.

<a id="troubleshooting"></a>

## Troubleshooting

| Symptom | Likely cause | Remedy |
| --- | --- | --- |
| `Shared group, cannot freeze` | The app shares a cgroup with the terminal, a protected process, or another large app | Launch it from your desktop launcher, or with `systemd-run --user --scope`; see [Shared groups](#shared-groups) |
| `Not allowed to freeze <app>` | The cgroup is not writable by your user: not cgroup v2, or not delegated | Run the [system check](#quick-start); make sure you are in a normal systemd user session |
| `Paused <app>, but its memory cannot be reclaimed` | The memory controller is not delegated to your user | Confirm `memory` appears in your `user@UID.service` `cgroup.controllers`; see the system check |
| `released 0 MB` or a very small number | No swap, swap is full, or the kernel is older than 5.19 | `swapon --show`, free some swap, or upgrade the kernel |
| An app is slow right after unfreezing | Its pages are being read back from swap | Expected; it speeds up within a few seconds. A faster swap device (NVMe) helps |
| Text looks blocky | No usable system font was found | Install DejaVu, Liberation or Noto Sans; see [Fonts](#configuration) |
| Text looks very thin | A variable font was picked up | Use static `.ttf` files; see [Fonts](#configuration) |
| `GPU setup failed` | No working Vulkan driver | Install your GPU's Vulkan driver and check `vulkaninfo --summary` |
| Window does not appear on Wayland | Running through XWayland is unavailable | Install XWayland, or rebuild with `-DPHM_GLFW_WAYLAND=ON` |

<details>
<summary><b>Verify a freeze from a terminal</b></summary>
<br>

```bash
PID=<a pid of the app>
CG=/sys/fs/cgroup$(cut -d: -f3 /proc/$PID/cgroup)

cat $CG/cgroup.events              # "frozen 1" while the app is frozen
cat $CG/memory.current             # bytes still resident; drops after a freeze
grep -i swap /proc/$PID/smaps_rollup   # swap used by the process
```

</details>

<details>
<summary><b>Code map</b></summary>
<br>

| Path | What |
| --- | --- |
| `src/main.cpp` | window, GPU and input plumbing |
| `src/hibernate/system.h` | the Linux backend: scan `/proc`, group apps, freeze via cgroup v2, reclaim to swap, worker thread |
| `src/hibernate/app.h` | the interface: memory tank, app list, selection, buttons, theme |
| `src/ui/` | the immediate-mode renderer, widgets, animation, theme and typography |
| `src/gpu/` | wgpu-native device, surface and frame setup |
| `src/window/` | GLFW window and event callbacks |
| `assets/` | README graphics |
| `.github/workflows/` | `ci.yml` (build + checks on every push and PR) and `release.yml` (publishes a release when a `vX.Y.Z` tag is pushed) |
| `CHANGELOG.md`, `docs/RELEASING.md` | release history and the steps for cutting a release |

</details>

## Roadmap

**Done**

- [x] Per-app freeze and thaw with the cgroup v2 freezer
- [x] Memory reclaimed to swap, with zswap bypassed and the result reported
- [x] Live memory tank, PSS-based per-app RAM and swap figures
- [x] Multi-select freeze, Unfreeze all, light and dark themes
- [x] Protected-process list and shared-group detection
- [x] Everything thaws on exit; no bundled fonts or other binary assets
- [x] Continuous integration and tag-driven GitHub releases with checksums

**Not included yet**

- [ ] Automatic hibernation of apps that have been idle for a set time
- [ ] Remembering preferences (theme, selection) between runs
- [ ] Freezing apps that share a cgroup, by moving them into their own
- [ ] cgroup v1 and non-systemd setups
- [ ] Automated tests
- [ ] Packaging (Flatpak / AppImage / distribution packages)

<a id="faq"></a>

## FAQ

<details>
<summary><b>Will I lose unsaved work?</b></summary>
<br>
No. Freezing pauses an app; it does not close or signal it. Its windows and documents are exactly as you left
them when you unfreeze. The one real risk is the same as for any suspended program: a connection that depended
on the app being awake (a download, a video call, a login session) may not survive the pause.
</details>

<details>
<summary><b>Does it need root?</b></summary>
<br>
No. systemd delegates the freezer and (by default) the memory controller to your user's cgroup subtree, and
the manager works only inside it. If your distribution does not delegate the memory controller, apps can still
be frozen but their memory will not be reclaimed; see <a href="#troubleshooting">Troubleshooting</a>.
</details>

<details>
<summary><b>Why does it send memory to swap instead of just pausing?</b></summary>
<br>
A paused app still holds its memory. Reclaiming it is what returns RAM to the system. Because a frozen app
cannot touch its pages, moving them out costs nothing while it is frozen.
</details>

<details>
<summary><b>Why is my favourite app marked "cannot freeze"?</b></summary>
<br>
It shares a cgroup with something that must not be frozen, usually because it was started from a terminal. See
<a href="#shared-groups">Shared groups</a> for the two-line fix.
</details>

<details>
<summary><b>Will it freeze my desktop, audio or SSH session?</b></summary>
<br>
No. Those processes are on the protected list, and any app sharing a group with them is refused as well.
</details>

<details>
<summary><b>Does it work on Wayland?</b></summary>
<br>
Yes, through XWayland by default. Build with <code>-DPHM_GLFW_WAYLAND=ON</code> for a native Wayland window.
</details>

<details>
<summary><b>Where are my settings stored?</b></summary>
<br>
Nowhere. There are no settings files; the theme resets each launch.
</details>

## Built with

Process Hibernation Manager stands on excellent open-source work. Each component below is used under **its own
license**, which remains with its authors; nothing in this README relicenses them.

[GLFW](https://www.glfw.org) · [wgpu-native](https://github.com/gfx-rs/wgpu-native) ·
[stb_truetype](https://github.com/nothings/stb) · [nlohmann/json](https://github.com/nlohmann/json) ·
and the Linux kernel's [cgroup v2](https://docs.kernel.org/admin-guide/cgroup-v2.html) freezer and memory
controller.

<br>

<div align="center">

<img src="assets/divider.svg" alt="" width="80%">

<br>

## © Copyright

**Copyright © 2026 Somil Jain. All rights reserved.**

This software, its source code, documentation, graphics and all other materials in this repository are the
exclusive property of the copyright holder. **No license is granted.** You may not copy, modify, merge,
publish, distribute, sublicense, sell or create derivative works from any part of it without prior written
permission from the copyright holder.

Third-party components named above remain the property of their respective owners and are used under their
own licenses.

<sub>For permissions and enquiries: jainsomil2006@gmail.com</sub>

<br>

<sub>Made with care, for people who are tired of closing tabs.</sub>

</div>
