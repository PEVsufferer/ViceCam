# Changelog

## v1.2.2 (2026-12-22)

### Changed
- CI release workflow now attests `dist/SHA256SUMS.txt` alongside the release `.zip` and `.asi` via `actions/attest-build-provenance@v2`.
- Standardized the **Security & Verification** section in `README.md` with offline single-player details, GPL-3.0-or-later licensing, and `SHA256SUMS.txt` + GitHub attestation verification commands.
- Aligned `THIRD_PARTY_NOTICES.md` header and packaging comment for license consistency.
- Maintenance release only: zero functional, gameplay, or config-breaking changes.

## v1.2.1

### Fixed
- Installing and restoring the shared script-tick hook now holds the `Local\ViceSuite_ScriptHook_Lock` mutex (bounded wait), so VImenu, ViceCam and ViceDrive never patch the hook at the same time, whatever order they load in.

## v1.1.0

### Changed
- ViceCam now loads as a standard ASI plugin (Ultimate ASI Loader or similar) or as a VISE plugin. Releases ship `ViceCam-v<version>-win64.zip` with `ViceCam.asi` and the license files.
- `InitializeASI` export; hooks are installed only once Direct3D 12 and a game window are up.
- Under VISE, script ticks and natives go through the VISE host. **Settings & System** shows the active runtime.

### Removed
- `ViceCamLauncher.exe` and process injection, including its click-to-rebind screen. Rebind in `ViceCam.ini`.
- The unused `profiles/` folder.

## v1.0.1
- Chains the script-thread hook with an external VISE core.
- Recovers from DXGI device removal.

## v1.0.0
- Initial release: DirectX 12 FreeCam, teleport and benchmark tours.
