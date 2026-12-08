// Copyright (c) 2026 MadMike. MIT License.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <D2RLPlugin/api.h>
#include "tooltip.h"
#include "txt_catalog.h"
#include <mutex>
#include <cstring>
#include <atomic>

namespace {
namespace Hints = MadMike::GrailRunewords;
namespace Events = D2RL::SharedEvents;
namespace Comm = D2RL::PluginCommunication;
using namespace RunewordTooltip;
constexpr D2RL::PluginInfo Info{
    .infoSize = D2RL::PluginInfoSize, .abiVersion = D2RL_PLUGIN_ABI_VERSION,
    .id = "runeword-tooltip", .name = "Runeword Tooltip", .version = "1.0.0", .author = "MadMike",
    .description = "Hold a modifier over an empty socketed base to list Grail On or TXT runewords, with optional collection colors.",
    .flags = D2RL::PluginFlags::Client | D2RL::PluginFlags::NativeHooks,
};
const D2RL::PluginContext* Context{};
const D2RL::SharedEventService* EventsApi{};
const D2RL::ItemService* ItemsApi{};
const D2RL::InventoryService* InventoryApi{};
const D2RL::PluginCommunicationService* Communication{};
const D2RL::LocalizationService* LocalizationApi{};
Comm::AcquiredService Acquired{.structSize = Comm::AcquiredServiceSize};
const Hints::Service* Provider{};
Events::ListenerHandle TooltipHandle{};
std::mutex StateLock;
Settings Config;
TxtCatalog FallbackCatalog;
std::string FallbackError;
bool FallbackReported{};
std::size_t Page{}, Pages{};
std::uint32_t HoverRuntime{}, HoverSeed{}, HoverCode{}, HoverSockets{};
D2RL::ItemHandle HoverHandle{};
POINT HoverPoint{};
bool HoverPointValid{};
int WheelRemainder{};
ULONGLONG LastHover{}, NextAcquire{};
bool ProviderWarning{};

bool Foreground() noexcept {
    DWORD pid{};
    return GetWindowThreadProcessId(GetForegroundWindow(), &pid) && pid == GetCurrentProcessId();
}
bool NativeKeyDown(unsigned key) noexcept { return (GetAsyncKeyState(static_cast<int>(key)) & 0x8000) != 0; }
bool (*InFront)() noexcept = Foreground;
bool (*KeyDown)(unsigned) noexcept = NativeKeyDown;
bool Held() noexcept { return Config.enabled && InFront() && KeyDown(Config.modifier); }
void ResetHover() {
    Page = Pages = 0; HoverRuntime = HoverSeed = HoverCode = HoverSockets = 0;
    HoverHandle = 0; LastHover = 0; HoverPointValid = false; WheelRemainder = 0;
}
#include "wheel_input.h"
bool Reload() {
    std::vector<char> text(65536);
    std::uint32_t required{};
    if (!Context->ReadConfig(text.data(), static_cast<std::uint32_t>(text.size()), &required)) return false;
    auto next = ParseSettings(text.data());
    std::filesystem::path folder;
    if(!next.txtDirectory.empty())folder=std::filesystem::path(std::u8string(next.txtDirectory.begin(),next.txtDirectory.end()));
    else if(Context->modDirectory&&*Context->modDirectory)folder=std::filesystem::path(Context->modDirectory)/L"data/global/excel";
    else if(Context->scopeRootDirectory&&*Context->scopeRootDirectory)folder=std::filesystem::path(Context->scopeRootDirectory)/L"data/global/excel";
    TxtCatalog catalog;std::string error;
    if(folder.empty())error="No active loose TXT directory";
    else (void)catalog.Load(folder,error);
    std::lock_guard lock(StateLock);
    Config = std::move(next); FallbackCatalog=std::move(catalog);FallbackError=std::move(error);FallbackReported=false;ResetHover();
    return true;
}
bool AcquireProvider() {
    if (Provider) return true;
    if (!Communication) return false;
    const auto now = GetTickCount64();
    if (now < NextAcquire) return false;
    NextAcquire = now + 1000;
    Comm::AcquireServiceRequest request{.structSize = Comm::AcquireServiceRequestSize,
        .providerPluginId = Hints::Provider, .name = Hints::ServiceName,
        .minimumVersion = Hints::Version, .minimumTableSize = sizeof(Hints::Service)};
    Acquired = {.structSize = Comm::AcquiredServiceSize};
    if (Communication->acquireService(Context, &request, &Acquired) == Comm::Result::Success) {
        const auto* table = static_cast<const Hints::Service*>(Acquired.table);
        if (Acquired.tableSize >= sizeof(Hints::Service) && table && table->structSize >= sizeof(Hints::Service) && table->version == Hints::Version && table->enumerate) {
            Provider = table; return true;
        }
        (void)Communication->releaseService(Context, Acquired.handle);
        Acquired = {.structSize = Comm::AcquiredServiceSize};
    }
    if (!ProviderWarning) {
        Context->LogInfo("Runeword Tooltip: Grail On status service is unavailable. The TXT fallback uses gold names when matching tables are available.");
        ProviderWarning = true;
    }
    return false;
}
std::string TxtName(const std::string& key,const std::string& fallback) {
    if(!LocalizationApi||key.empty()||key.size()>1000)return fallback;
    const auto full="d2r:"+key;
    std::vector<char> text(4096);std::uint32_t required{};
    auto result=LocalizationApi->getStringByKey(Context,full.c_str(),text.data(),static_cast<std::uint32_t>(text.size()),&required);
    if(result==D2RL::Localization::Result::BufferTooSmall&&required>0&&required<=65536){
        text.resize(required);result=LocalizationApi->getStringByKey(Context,full.c_str(),text.data(),required,&required);
    }
    if(result==D2RL::Localization::Result::Success&&required>1&&required<=text.size()&&text[required-1]=='\0')return std::string(text.data());
    return fallback;
}
std::vector<Candidate> TxtCandidates(std::uint32_t code,std::uint32_t sockets) {
    if(!FallbackReported){
        if(FallbackCatalog.Ready())Context->LogInfo("Runeword Tooltip: using read-only TXT recipes; collection status is unknown and names are gold.");
        else Context->LogWarn(("Runeword Tooltip: TXT fallback unavailable: "+FallbackError+". Supply matching runes/itemtypes/weapons/armor/misc TXT files in the active mod or set txt_directory.").c_str());
        FallbackReported=true;
    }
    return FallbackCatalog.Match(code,sockets,TxtName);
}
struct Collection { std::vector<Candidate> entries; bool failed{}; };
bool __cdecl Collect(const Hints::Entry* entry, void* user) noexcept {
    auto& out = *static_cast<Collection*>(user);
    try {
        if (!entry || entry->structSize < sizeof(Hints::Entry) || !entry->key || !entry->name || !entry->runes
            || (entry->flags & ~Hints::Stored) || out.entries.size() >= 4096) { out.failed = true; return false; }
        out.entries.push_back({entry->key, entry->name, entry->runes, (entry->flags & Hints::Stored) != 0});
        return true;
    } catch (...) { out.failed = true; return false; }
}
void __cdecl OnTooltip(const D2RL::PluginContext*, Events::ItemTooltipEvent* event, void*) noexcept {
    try {
        std::lock_guard lock(StateLock);
        if (!event || event->structSize < Events::ItemTooltipEventRequiredSize || !event->text || event->capacity < 2) return;
        if (!Held()) { ResetHover(); return; }
        D2RL::PlayerHandle player{};
        if (InventoryApi->getLocalPlayer(Context, &player) != D2RL::Inventory::Result::Success || !player) { ResetHover(); return; }
        D2RL::Items::ItemInfo item{.structSize = D2RL::Items::ItemInfoSize};
        if (ItemsApi->getItemInfo(Context, event->item, &item) != D2RL::Items::Result::Success || !Eligible(item)) { ResetHover(); return; }
        // The socket count is authoritative, but also refuse a flagged completed runeword.
        D2RL::Items::ItemDetails details{.structSize = D2RL::Items::ItemDetailsSize};
        auto detailResult = ItemsApi->getItemDetails(Context, event->item, &details, nullptr, 0);
        if (detailResult == D2RL::Items::Result::InvalidArgument && details.statCount > 0 && details.statCount <= 4096) {
            std::vector<D2RL::Items::ItemStatValue> stats(details.statCount);
            detailResult = ItemsApi->getItemDetails(Context, event->item, &details, stats.data(), static_cast<std::uint32_t>(stats.size()));
        }
        if (detailResult != D2RL::Items::Result::Success || (details.flags & D2RL::Items::ItemDetailRuneword)) { ResetHover(); return; }
        Collection collected;
        const bool grail=AcquireProvider()&&Provider->enumerate(item.code,item.socketCount,Collect,&collected)==Hints::Result::Success&&!collected.failed;
        if(!grail)collected.entries=TxtCandidates(item.code,item.socketCount);
        std::stable_sort(collected.entries.begin(), collected.entries.end(), [](const Candidate& a, const Candidate& b) { return a.name < b.name; });
        const auto now = GetTickCount64();
        if (HoverRuntime != item.runtimeId || HoverSeed != item.itemSeed || HoverCode != item.code || HoverSockets != item.socketCount || now - LastHover > 500) { Page = 0; WheelRemainder = 0; }
        HoverRuntime = item.runtimeId; HoverSeed = item.itemSeed; HoverCode = item.code; HoverSockets = item.socketCount;
        Pages = (collected.entries.size() + Config.pageSize - 1) / Config.pageSize;
        if (!Pages) { ResetHover(); return; }
        Page %= Pages;
        const auto text = Render(collected.entries, Page, Config.pageSize, event->capacity);
        if (!text.empty()) {
            std::memcpy(event->text, text.c_str(), text.size() + 1);
            event->length = static_cast<std::uint32_t>(text.size());
            HoverHandle = event->item;
            HoverPointValid = GetCursorPos(&HoverPoint) != FALSE;
            LastHover = now;
            (void)WatchWheel();
        } else {
            ResetHover();
        }
    } catch (...) { Context->LogError("Runeword Tooltip could not build the tooltip; item and Grail storage were not changed."); }
}
D2RL::ConsoleCommandResult __cdecl Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext*, void*) noexcept {
    try {
        if (!Reload()) throw std::runtime_error("Could not read runeword-tooltip.toml");
        Context->WriteConsoleMessage("Runeword Tooltip settings reloaded. Hold the configured modifier and scroll the mouse wheel to browse long lists.");
        return D2RL::ConsoleCommandResult::Handled;
    } catch (const std::exception& e) { Context->WriteConsoleError(e.what()); return D2RL::ConsoleCommandResult::Failed; }
}
}

D2RL_PLUGIN_EXPORT const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept { return &Info; }
D2RL_PLUGIN_EXPORT bool D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept {
    try {
        if (!D2RL::HasContext(context) || !context->GetApi()) return false;
        Context = context;
        if (context->QueryService(&EventsApi) != D2RL::ServiceQueryResult::Success || !D2RL::HasSharedEventServiceField(EventsApi, D2RL::SharedEventServiceRequiredSize)
            || !EventsApi->registerItemTooltipListener || !EventsApi->unregisterItemTooltipListener
            || context->QueryService(&ItemsApi) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(ItemsApi, D2RL::ItemServiceDetailsFieldEnd)
            || !ItemsApi->getItemInfo || !ItemsApi->getItemDetails
            || context->QueryService(&InventoryApi) != D2RL::ServiceQueryResult::Success || !D2RL::HasInventoryServiceField(InventoryApi, D2RL::InventoryServiceRequiredSize)
            || !InventoryApi->getLocalPlayer) {
            context->LogError("Runeword Tooltip: required tooltip, item details or inventory service is unavailable."); return false;
        }
        if(context->QueryService(&Communication)!=D2RL::ServiceQueryResult::Success||!D2RL::HasPluginCommunicationServiceField(Communication,D2RL::PluginCommunicationServiceRequiredSize)
            ||!Communication->acquireService||!Communication->releaseService)Communication=nullptr;
        if(context->QueryService(&LocalizationApi)!=D2RL::ServiceQueryResult::Success||!D2RL::HasLocalizationServiceField(LocalizationApi,D2RL::LocalizationServiceRequiredSize)
            ||!LocalizationApi->getStringByKey)LocalizationApi=nullptr;
        WheelStopping = false;
        if (!Reload()) return false;
        const Events::ItemTooltipListener tooltip{.structSize = Events::ItemTooltipListenerSize,
            .region = Events::ItemTooltipRegion::Attributes, .position = Events::ItemTooltipPosition::Bottom,
            .callback = OnTooltip};
        if (EventsApi->registerItemTooltipListener(context, &tooltip, &TooltipHandle) != Events::Result::Success) return false;
        return context->RegisterConsoleCommand("runeword-tooltip", Command, "Reload Runeword Tooltip settings from its TOML.");
    } catch (const std::exception& e) { if (Context) Context->LogError(e.what()); return false; }
}
D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
    WheelStopping = true;
    if (TooltipHandle && EventsApi) (void)EventsApi->unregisterItemTooltipListener(Context, TooltipHandle);
    StopWheel();
    {
        std::lock_guard lock(StateLock);
        if (Acquired.handle && Communication) (void)Communication->releaseService(Context, Acquired.handle);
        Acquired = {.structSize = Comm::AcquiredServiceSize}; Provider = nullptr; ResetHover();
        TooltipHandle = 0;
    }
}
