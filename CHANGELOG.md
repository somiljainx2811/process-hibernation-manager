# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-12-20

First release.

### Added
- Per-app freeze and unfreeze with the cgroup v2 freezer, grouping processes into apps by executable and cgroup.
- Memory reclaim to swap after a freeze (`memory.reclaim`, up to 12 passes, zswap bypassed) with a status report.
- Live memory tank, with proportional (PSS) RAM and swap figures per app.
- Multi-select freeze, **Unfreeze all** (<kbd>Ctrl</kbd>+<kbd>R</kbd>), light and dark themes (<kbd>Ctrl</kbd>+<kbd>T</kbd>).
- Protected-process list and shared-cgroup detection; every frozen app is thawed on exit.
- GPU-rendered interface (GLFW + wgpu-native on Vulkan); no bundled fonts, system fonts are used.

[Unreleased]: https://github.com/OWNER/process-hibernation-manager/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/OWNER/process-hibernation-manager/releases/tag/v0.1.0
