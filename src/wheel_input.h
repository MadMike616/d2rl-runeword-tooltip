// Copyright (c) 2026 MadMike. MIT License.
// Included inside plugin.cpp's namespace. No SDK mutation APIs are used.
std::atomic<HWND> WheelWindow{};
std::atomic<bool> WheelStopping{};
std::atomic<unsigned> WheelCalls{};
std::mutex WheelLifecycleLock;
HHOOK WheelHook{};
DWORD WheelThread{};
bool WheelWarning{};

bool PageWheel(int delta, POINT point) noexcept {
    std::lock_guard lock(StateLock);
    if (WheelStopping || !Held()) { ResetHover(); return false; }
    if (!delta || Pages < 2 || !HoverPointValid || point.x != HoverPoint.x || point.y != HoverPoint.y
        || GetTickCount64() - LastHover > 500) { WheelRemainder = 0; return false; }
    D2RL::PlayerHandle player{};
    D2RL::Items::ItemInfo item{.structSize = D2RL::Items::ItemInfoSize};
    if (InventoryApi->getLocalPlayer(Context, &player) != D2RL::Inventory::Result::Success || !player
        || ItemsApi->getItemInfo(Context, HoverHandle, &item) != D2RL::Items::Result::Success || !Eligible(item)
        || item.runtimeId != HoverRuntime || item.itemSeed != HoverSeed || item.code != HoverCode || item.socketCount != HoverSockets) {
        ResetHover(); return false;
    }
    // Signed native wheel delta: one page per notch, including high-resolution
    // devices that split a notch across multiple messages. Never carry partial
    // movement into another item or a later modifier hold.
    const int total = WheelRemainder + delta;
    const int steps = total / WHEEL_DELTA;
    WheelRemainder = total % WHEEL_DELTA;
    if (steps > 0) Page = (Page + Pages - static_cast<std::size_t>(steps) % Pages) % Pages;
    else if (steps < 0) Page = (Page + static_cast<std::size_t>(-steps)) % Pages;
    return true;
}

// A thread-local WH_MOUSE hook receives queued mouse input before any window
// procedure, including Grail On's own scrolling wrapper. It never replaces a
// WNDPROC, creates a worker, or observes another process/thread's input.
LRESULT CALLBACK WheelProc(int code, WPARAM message, LPARAM payload) noexcept {
    struct ActiveCall {
        ActiveCall() { ++WheelCalls; }
        ~ActiveCall() { --WheelCalls; }
    } active;
    if (code == HC_ACTION && !WheelStopping && message == WM_MOUSEWHEEL && payload) {
        const auto& input = *reinterpret_cast<const MOUSEHOOKSTRUCTEX*>(payload);
        const auto window = WheelWindow.load();
        if (window && IsWindow(window) && GetAncestor(input.hwnd, GA_ROOT) == window
            && PageWheel(static_cast<short>(HIWORD(input.mouseData)), input.pt)) return 1;
    }
    return CallNextHookEx(nullptr, code, message, payload);
}

bool AttachWheel(HWND window) noexcept {
    std::lock_guard lock(WheelLifecycleLock);
    DWORD process{};
    const auto owner = GetWindowThreadProcessId(window, &process);
    if (WheelStopping || !IsWindow(window) || process != GetCurrentProcessId() || owner != GetCurrentThreadId()) return false;
    if (WheelHook && WheelThread == owner) { WheelWindow = window; return true; }
    if (WheelHook && !UnhookWindowsHookEx(WheelHook)) return false;
    WheelHook = nullptr; WheelWindow = nullptr; WheelThread = 0;
    const auto hook = SetWindowsHookExW(WH_MOUSE, WheelProc, nullptr, owner);
    if (!hook) return false;
    WheelHook = hook; WheelThread = owner;
    WheelWindow = window;
    return true;
}
bool EnsureWheel() noexcept {
    if (WheelStopping) return false;
    POINT point{};
    const auto window = GetCursorPos(&point) ? GetAncestor(WindowFromPoint(point), GA_ROOT) : nullptr;
    if (AttachWheel(window)) return true;
    if (!WheelWarning) {
        Context->LogWarn("Runeword Tooltip: could not attach the mouse wheel on the hovered game's window-owning UI thread. Wheel paging is unavailable until attachment succeeds.");
        WheelWarning = true;
    }
    return false;
}
bool (*WatchWheel)() noexcept = EnsureWheel;

void StopWheel() noexcept {
    WheelStopping = true;
    bool removed = true;
    {
        std::lock_guard lock(WheelLifecycleLock);
        if (WheelHook) removed = UnhookWindowsHookEx(WheelHook) != FALSE;
        WheelHook = nullptr; WheelWindow = nullptr; WheelThread = 0;
    }
    // Unhook may return while a callback is finishing on the owning UI thread.
    // Do not hold StateLock during this bounded drain.
    const auto deadline = GetTickCount64() + 1000;
    while (WheelCalls && GetTickCount64() < deadline) Sleep(1);
    if (!removed || WheelCalls) {
        // Never unload code still reachable by a native input callback.
        HMODULE module{};
        (void)GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
            reinterpret_cast<LPCWSTR>(&WheelProc), &module);
        Context->LogWarn("Runeword Tooltip: wheel cleanup could not finish. The inactive callback module is retained until process exit.");
    }
}
