# Hook Inventory — Runeword Tooltip

## Plugin metadata

| Field | Value |
|---|---|
| Plugin name | Runeword Tooltip |
| Plugin ID | runeword-tooltip |
| Release version | 1.0.1 |
| Inventory updated | 2026-12-08 |
| Source revision | v1.0.1 release source |
| D2R build(s) audited | No game-code hooks; Win32 UI-thread input; per-build in-game validation remains required |
| D2RLoader SDK / Plugin ABI | SDK 0.5.0 at 8d6bf3633554800f0f870d9ae84fc1935ce223a3 / ABI 5 |
| Audit status | Complete |

## Scope and method

Inspected src/plugin.cpp, src/wheel_input.h, src/tooltip.h, src/txt_catalog.h,
include/grail_runeword_service.h and src/plugin.rc. One process-local UI-thread
WH_MOUSE hook handles vertical wheel messages before window procedures.
No WNDPROC, vtable or shared slot is replaced. No inline detours, CALL/JMP
redirects, byte/NOP patches or MinHook targets are installed. SDK tooltip
listeners and plugin communication are ordinary service callbacks.

## Hook sites

| Site ID | Type | Target | Address / identifier | Operation | Guard / validation | Source reference | Notes |
|---|---|---|---|---|---|---|---|
| H-01 | Win32 input-message | WH_MOUSE on the hovered game window's owning UI thread; WM_MOUSEWHEEL | N/A | Observe the current process/thread's queued mouse input; consume only active held-tooltip paging | Exact process/current thread ownership; valid window; modifier/foreground; matching pointer; fresh multi-page tooltip; live player/item identity and empty sockets; HC_ACTION only; signed accumulated wheel delta | src/wheel_input.h AttachWheel / WheelProc / PageWheel / StopWheel | Other input calls CallNextHookEx. Unhook on unload; bounded active-call drain; inert module retention on exceptional cleanup failure. |

## Known collision overlaps

None identified in the current inventory; this is not a compatibility guarantee.

| Other plugin | Shared target | Relationship | Evidence / notes |
|---|---|---|---|
| None | None identified | No same interception target found | Shared wheel-message routing is described below |

## Audit notes

H-01 and src/wheel_input.h are unchanged from the tested private wheel
implementation. Public-release changes cache validated TXT type ancestry and
clean documentation/version metadata; they add no interception sites.

Runtime checks validate required service sizes and fields. The optional Grail
table is validated and leased until unload. Each tooltip verifies the local
player, item details, empty sockets and modifier/foreground state. Input
rechecks item identity, freshness and pointer position before paging. Item
changes, release, invalid gameplay state and settings reload discard partial
deltas. HC_NOREMOVE does not advance pages; horizontal wheel and keyboard
input remain native. Unknown collection status falls back to matching TXT.

Grail On's own wheel handler uses a WNDPROC wrapper. This plugin's WH_MOUSE
stage precedes that handler, so qualifying tooltip input is consumed first.
It does not replace Grail On's WNDPROC. Other plugins can intercept input
earlier; broader compatibility needs user testing.

The independent tooltip DLL has no Grail storage access or mutation hooks.
The optional Grail On provider retains its own separately audited hooks.
Automated coverage includes actual Win32 hook installation/removal on an
invisible test-owned window, callback guards, forwarding and pagination.
Automated checks do not replace user-run game and UI-scale verification.

2026-12-08 maintenance: links the permitted Grail On fork and its release;
all tooltip matching, input, rendering and hook code are unchanged. Only version
metadata and integration documentation changed.
