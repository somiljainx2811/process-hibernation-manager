# Releasing

Releases are cut by pushing a version tag. The `Release` workflow builds on Ubuntu 22.04, packages the binary,
and publishes a GitHub release with a SHA-256 checksum.

1. Pick the next version (`MAJOR.MINOR.PATCH`).
2. Set the same version in `CMakeLists.txt`: `project(process-hibernation-manager VERSION X.Y.Z ...)`.
3. In `CHANGELOG.md`, rename `[Unreleased]` content into a new `## [X.Y.Z] - YYYY-MM-DD` section and update the
   compare links at the bottom.
4. Commit and push to the default branch, and wait for CI to pass.
5. Tag and push:

   ```bash
   git tag -a vX.Y.Z -m "vX.Y.Z"
   git push origin vX.Y.Z
   ```

The workflow fails early if the tag does not match the CMake version or if `CHANGELOG.md` has no entry for it.
Use a tag such as `v0.2.0-rc.1` for a pre-release (the CMake version stays `0.2.0`).

**Fixing a bad release:** delete the release and the tag (`gh release delete vX.Y.Z --cleanup-tag`), fix the
problem, then tag again. Do not move a published tag.
