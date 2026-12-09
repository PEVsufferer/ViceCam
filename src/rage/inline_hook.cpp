// Adapted from letilav0/VISE (core/src/inline_hook.cpp)
// Copyright (c) 2026 letilav0 - Licensed under the MIT License.

#include "inline_hook.h"

#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#  define NOMINMAX
#endif
#include <Windows.h>

#include <cstring>
#include <string_view>

namespace vc::rage {
namespace {

void SetError(std::string* outError, std::string_view message) {
    if (outError != nullptr) {
        outError->assign(message);
    }
}

void WriteAbsJmp64(uint8_t* dst, std::uintptr_t address) noexcept {
    // FF 25 00 00 00 00 <u64> : jmp qword ptr [rip + 0]
    dst[0] = 0xFFu;
    dst[1] = 0x25u;
    dst[2] = 0x00u;
    dst[3] = 0x00u;
    dst[4] = 0x00u;
    dst[5] = 0x00u;
    const uint64_t addr64 = static_cast<uint64_t>(address);
    std::memcpy(dst + 6u, &addr64, sizeof(addr64));
}

} // namespace

InlineHook::~InlineHook() noexcept {
    (void)Uninstall();
}

InlineHook::InlineHook(InlineHook&& other) noexcept
    : target_(other.target_),
      trampoline_(other.trampoline_),
      originalBytes_(other.originalBytes_),
      patchLen_(other.patchLen_),
      installed_(other.installed_) {
    other.target_ = nullptr;
    other.trampoline_ = nullptr;
    other.originalBytes_.fill(0);
    other.patchLen_ = 0u;
    other.installed_ = false;
}

InlineHook& InlineHook::operator=(InlineHook&& other) noexcept {
    if (this != &other) {
        (void)Uninstall();
        target_ = other.target_;
        trampoline_ = other.trampoline_;
        originalBytes_ = other.originalBytes_;
        patchLen_ = other.patchLen_;
        installed_ = other.installed_;

        other.target_ = nullptr;
        other.trampoline_ = nullptr;
        other.originalBytes_.fill(0);
        other.patchLen_ = 0u;
        other.installed_ = false;
    }
    return *this;
}

bool InlineHook::Install(void* target,
                         void* detour,
                         std::span<const uint8_t> expectedPrologue,
                         std::size_t patchLen,
                         std::string* outError,
                         std::atomic<void*>* outTrampoline) {
    if (outError != nullptr) {
        outError->clear();
    }
    if (installed_) {
        SetError(outError, "inline hook is already installed");
        return false;
    }
    if (target == nullptr) {
        SetError(outError, "inline hook target must not be null");
        return false;
    }
    if (detour == nullptr) {
        SetError(outError, "inline hook detour must not be null");
        return false;
    }
    if (patchLen < kMinPatchLen || patchLen > kMaxPatchLen) {
        SetError(outError, "inline hook patchLen must be between 14 and 64 bytes");
        return false;
    }
    if (expectedPrologue.empty() || expectedPrologue.size() != patchLen) {
        SetError(outError, "expectedPrologue size must equal patchLen");
        return false;
    }

    const auto* targetBytes = static_cast<const uint8_t*>(target);
    if (std::memcmp(targetBytes, expectedPrologue.data(), patchLen) != 0) {
        SetError(outError, "target prologue does not match expected bytes");
        return false;
    }

    const std::size_t trampolineSize = patchLen + kMinPatchLen;
    // Allocate W^X-safe RW memory first, populate trampoline, then transition to RX.
    void* tramp = VirtualAlloc(nullptr, trampolineSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (tramp == nullptr) {
        SetError(outError, "VirtualAlloc failed for inline hook trampoline");
        return false;
    }

    auto* trampBytes = static_cast<uint8_t*>(tramp);
    std::memcpy(trampBytes, targetBytes, patchLen);
    const std::uintptr_t resumeAddr = reinterpret_cast<std::uintptr_t>(targetBytes) + patchLen;
    WriteAbsJmp64(trampBytes + patchLen, resumeAddr);

    DWORD trampOldProt = 0;
    if (!VirtualProtect(tramp, trampolineSize, PAGE_EXECUTE_READ, &trampOldProt)) {
        (void)VirtualFree(tramp, 0, MEM_RELEASE);
        SetError(outError, "VirtualProtect failed for inline hook trampoline");
        return false;
    }
    (void)FlushInstructionCache(GetCurrentProcess(), tramp, trampolineSize);

    if (outTrampoline != nullptr) {
        outTrampoline->store(tramp, std::memory_order_release);
    }

    DWORD targetOldProt = 0;
    if (!VirtualProtect(target, patchLen, PAGE_EXECUTE_READWRITE, &targetOldProt) &&
        !VirtualProtect(target, patchLen, PAGE_READWRITE, &targetOldProt)) {
        if (outTrampoline != nullptr) {
            outTrampoline->store(nullptr, std::memory_order_release);
        }
        (void)VirtualFree(tramp, 0, MEM_RELEASE);
        SetError(outError, "VirtualProtect failed for inline hook target");
        return false;
    }

    originalBytes_.fill(0);
    std::memcpy(originalBytes_.data(), targetBytes, patchLen);

    std::array<uint8_t, kMaxPatchLen> patchBytes{};
    WriteAbsJmp64(patchBytes.data(), reinterpret_cast<std::uintptr_t>(detour));
    for (std::size_t i = kMinPatchLen; i < patchLen; ++i) {
        patchBytes[i] = 0x90u;
    }

    std::memcpy(target, patchBytes.data(), patchLen);

    DWORD restoreProt = 0;
    (void)VirtualProtect(target, patchLen, targetOldProt, &restoreProt);
    (void)FlushInstructionCache(GetCurrentProcess(), target, patchLen);

    target_ = target;
    trampoline_ = tramp;
    patchLen_ = patchLen;
    installed_ = true;
    return true;
}

bool InlineHook::Uninstall() noexcept {
    if (!installed_ || target_ == nullptr || patchLen_ == 0u) {
        return false;
    }

    RestoreBytesForProcessExit();

    if (trampoline_ != nullptr) {
        (void)VirtualFree(trampoline_, 0, MEM_RELEASE);
    }

    target_ = nullptr;
    trampoline_ = nullptr;
    originalBytes_.fill(0);
    patchLen_ = 0u;
    installed_ = false;
    return true;
}

void InlineHook::RestoreBytesForProcessExit() noexcept {
    if (!installed_ || target_ == nullptr || patchLen_ == 0u) {
        return;
    }

    DWORD oldProt = 0;
    if (!VirtualProtect(target_, patchLen_, PAGE_EXECUTE_READWRITE, &oldProt) &&
        !VirtualProtect(target_, patchLen_, PAGE_READWRITE, &oldProt)) {
        return;
    }

    std::memcpy(target_, originalBytes_.data(), patchLen_);

    DWORD restoreProt = 0;
    (void)VirtualProtect(target_, patchLen_, oldProt, &restoreProt);
    (void)FlushInstructionCache(GetCurrentProcess(), target_, patchLen_);
}

} // namespace vc::rage
