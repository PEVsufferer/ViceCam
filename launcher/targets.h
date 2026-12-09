#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace vcl {

// A saved game in ViceCamLauncher.ini.
struct Target {
    std::wstring name;
    std::wstring path;
    std::wstring args;
};

// ViceCamLauncher.ini, UTF-16 (so non-ASCII paths survive). Missing file = empty list.
std::vector<Target> LoadTargets(const std::filesystem::path& ini);
bool SaveTargets(const std::filesystem::path& ini, const std::vector<Target>& targets);

// Adds `path` (or finds it, case-insensitively), moves it to the front (most recent first)
// and, when given, updates its args. Returns the target (now at index 0).
Target& TouchTarget(std::vector<Target>& targets, const std::wstring& path, const std::wstring* args = nullptr);

// FileDescription / ProductName from the exe's version resource, else the file stem.
std::wstring DisplayNameFor(const std::wstring& exePath);

enum class ProfileState { Ready, Probe };

// <asiDir>\profiles\<exe stem>.ini — the file ViceCam loads for that game.
std::filesystem::path ProfilePathFor(const std::filesystem::path& asiDir, const std::wstring& exePath);
ProfileState DetectProfile(const std::filesystem::path& asiDir, const std::wstring& exePath);

// Copies profiles\_template.ini to profiles\<exe stem>.ini and fills [Meta] GameName and
// Executable. Never overwrites an existing profile.
bool CreateProfileFromTemplate(const std::filesystem::path& asiDir, const std::wstring& exePath,
    std::filesystem::path& created, std::wstring& error);

} // namespace vcl
