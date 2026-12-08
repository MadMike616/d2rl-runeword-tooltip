// Copyright (c) 2026 MadMike. MIT License.
#include "../src/plugin.cpp"
#include <iostream>
#include <cstdlib>
namespace {
unsigned checks{};
void Check(bool ok, const char* text) { ++checks; if (!ok) { std::cerr << text << '\n'; std::exit(1); } }
bool held = true, foreground = true, live = true, stored = true;
unsigned emitted = 2, queries{}, detailsCalls{};
unsigned acquisitions{}, releases{};
bool missingProvider{}, malformedProvider{};
Hints::Service published{sizeof(Hints::Service),1,nullptr};
Comm::Result __cdecl Acquire(const D2RL::PluginContext*,const Comm::AcquireServiceRequest* request,Comm::AcquiredService* out) noexcept {
    ++acquisitions;
    if(std::strcmp(request->providerPluginId,"grail-on")||std::strcmp(request->name,"runeword-candidates-v1")||request->minimumVersion!=1||request->minimumTableSize!=sizeof(Hints::Service))return Comm::Result::InvalidArgument;
    if(missingProvider)return Comm::Result::NotFound;
    out->handle=99;out->table=&published;out->tableSize=sizeof(published);out->serviceVersion=1;
    published.version=malformedProvider?99:1;return Comm::Result::Success;
}
Comm::Result __cdecl Release(const D2RL::PluginContext*,Comm::ServiceHandle handle) noexcept {if(handle==99)++releases;return Comm::Result::Success;}
D2RL::Items::ItemInfo fixture{.structSize = D2RL::Items::ItemInfoSize};
std::uint32_t detailFlags{};
bool __cdecl TestHeld(unsigned) noexcept { return held; }
bool __cdecl TestForeground() noexcept { return foreground; }
bool __cdecl TestWatchWheel() noexcept { return true; }
unsigned forwardedWheels{}, forwardedKeys{};
LRESULT CALLBACK TestWindowProc(HWND w,UINT message,WPARAM wp,LPARAM lp) {
    if(message==WM_MOUSEWHEEL){++forwardedWheels;return 77;}
    if(message==WM_KEYDOWN){++forwardedKeys;return 78;}
    return DefWindowProcW(w,message,wp,lp);
}
D2RL::Inventory::Result __cdecl Player(const D2RL::PluginContext*, D2RL::PlayerHandle* p) noexcept { *p = live ? 1 : 0; return D2RL::Inventory::Result::Success; }
D2RL::Items::Result __cdecl Item(const D2RL::PluginContext*, D2RL::ItemHandle, D2RL::Items::ItemInfo* out) noexcept { *out = fixture; return D2RL::Items::Result::Success; }
D2RL::Items::Result __cdecl Details(const D2RL::PluginContext*, D2RL::ItemHandle, D2RL::Items::ItemDetails* out, D2RL::Items::ItemStatValue*, std::uint32_t capacity) noexcept {
    ++detailsCalls; out->flags = detailFlags; out->statCount = 1;
    return capacity ? D2RL::Items::Result::Success : D2RL::Items::Result::InvalidArgument;
}
D2RL::Localization::Result __cdecl Localized(const D2RL::PluginContext*,const char* key,char* out,std::uint32_t size,std::uint32_t* required) noexcept {
    if(std::strcmp(key,"d2r:RW_A"))return D2RL::Localization::Result::NotFound;
    constexpr char value[]="Localized first";*required=sizeof(value);
    if(!out||size<sizeof(value))return D2RL::Localization::Result::BufferTooSmall;
    std::memcpy(out,value,sizeof(value));return D2RL::Localization::Result::Success;
}
Hints::Result __cdecl Enumerate(std::uint32_t, std::uint32_t, Hints::Visitor visit, void* user) noexcept {
    ++queries;
    for (unsigned i = 0; i < emitted; ++i) {
        const auto name = std::string("Word ") + std::to_string(i);
        const Hints::Entry e{sizeof(Hints::Entry), stored ? Hints::Stored : 0U, static_cast<int>(i), 0, name.c_str(), name.c_str(), "El Rune + Eld Rune"};
        if (!visit(&e, user)) break;
    }
    return Hints::Result::Success;
}
std::string Hover() {
    char text[65536]{};
    Events::ItemTooltipEvent e{.structSize = Events::ItemTooltipEventSize, .item = 5, .text = text, .capacity = sizeof(text)};
    OnTooltip(nullptr, &e, nullptr);
    // This synthetic tooltip does not run in the interactive desktop. Supply
    // the pointer snapshot that a real hover captures with GetCursorPos.
    if(e.length){HoverPoint={8,8};HoverPointValid=true;}
    Check(e.length == std::strlen(text), "Tooltip byte length must match text");
    return text;
}
}
int main(int argc,char** argv) {
    D2RL::PluginApi api{.apiSize = D2RL::PluginApiSize};
    D2RL::PluginContext context{.contextSize = sizeof(context), .abiVersion = D2RL_PLUGIN_ABI_VERSION, .api = &api};
    D2RL::ItemService items{.serviceSize = D2RL::ItemServiceSize, .serviceVersion = 1, .getItemInfo = Item, .getItemDetails = Details};
    D2RL::InventoryService inventory{.serviceSize = D2RL::InventoryServiceSize, .serviceVersion = 1, .getLocalPlayer = Player};
    Hints::Service hints{sizeof(Hints::Service), 1, Enumerate};
    Context = &context; ItemsApi = &items; InventoryApi = &inventory; Provider = &hints; KeyDown = TestHeld; InFront = TestForeground; WatchWheel = TestWatchWheel;
    fixture.quality = D2RL::Items::Quality::Normal; fixture.socketCount = 2; fixture.runtimeId = 50; fixture.itemSeed = 123;
    Check(Hover().find("\xee\x81\xbe" "2Word 0") != std::string::npos, "Stored name must use native green control");
    Check(detailsCalls == 2, "Item details must retry the SDK InvalidArgument count contract");
    stored = false; Check(Hover().find("\xee\x81\xbe" "1Word 0") != std::string::npos, "Withdrawal must immediately use native red control");
    const auto before = queries; fixture.socketedItemCount = 1; Check(Hover().empty() && queries == before, "Partially filled base must never query recipes");
    fixture.socketedItemCount = 2; Check(Hover().empty(), "Full base must be excluded");
    fixture.socketedItemCount = 0; fixture.socketCount = 0; Check(Hover().empty(), "Unsocketed base must be excluded");
    fixture.socketCount = 2;
    for (const auto q : {D2RL::Items::Quality::Magic,D2RL::Items::Quality::Rare,D2RL::Items::Quality::Set,D2RL::Items::Quality::Unique,D2RL::Items::Quality::Crafted}) { fixture.quality = q; Check(Hover().empty(), "Ineligible item quality"); }
    fixture.quality = D2RL::Items::Quality::Superior; Check(!Hover().empty(), "Superior bases eligible");
    fixture.quality = D2RL::Items::Quality::Inferior; Check(!Hover().empty(), "Nonmagical inferior bases eligible");
    detailFlags = D2RL::Items::ItemDetailRuneword; Check(Hover().empty(), "Completed runeword flagged by SDK excluded"); detailFlags = 0;
    held = false; Check(Hover().empty(), "Released modifier hides immediately"); held = true;
    foreground = false; Check(Hover().empty(), "Foreground loss hides"); foreground = true;
    live = false; Check(Hover().empty(), "No local player hides"); live = true;
    emitted = 29; Config.pageSize = 8; auto text = Hover();
    Check(text.find("1 / 4") != text.npos && text.find("Word 28") == text.npos, "29 recipes paginate into four pages");
    Check(PageWheel(-WHEEL_DELTA,HoverPoint) && Page == 1, "Held wheel down advances and consumes only active paging");
    Check(Hover().find("2 / 4") != std::string::npos, "Tooltip rebuild displays chosen page");
    PageWheel(WHEEL_DELTA,HoverPoint); Check(Page==0,"Wheel up reverses");
    PageWheel(WHEEL_DELTA,HoverPoint); Check(Page==3,"Wheel up wraps to last page");
    PageWheel(-WHEEL_DELTA,HoverPoint); Check(Page==0,"Wheel down wraps to first page");
    Check(PageWheel(-60,HoverPoint)&&Page==0&&WheelRemainder==-60,"Partial high-resolution wheel delta accumulates");
    Check(PageWheel(-60,HoverPoint)&&Page==1&&WheelRemainder==0,"Two half-notch deltas advance one page");
    Check(PageWheel(-240,HoverPoint)&&Page==3,"Multiple notches advance multiple pages");
    auto otherPoint=HoverPoint;otherPoint.x++;
    Check(!PageWheel(-120,otherPoint)&&Page==3,"Moving off last tooltip position preserves native wheel input");
    fixture.itemSeed++; Check(Hover().find("1 / 4") != std::string::npos,"New item identity resets pagination");
    held=false; Check(!PageWheel(-120,HoverPoint)&&Pages==0,"Unheld wheel remains native and resets partial state"); held=true;
    Hover();PageWheel(-60,HoverPoint);fixture.itemSeed++;Hover();Check(WheelRemainder==0,"Item change clears accumulated partial delta");
    live=false;Check(!PageWheel(-120,HoverPoint),"Game exit yields native wheel");live=true;Hover();
    fixture.socketedItemCount=1;Check(!PageWheel(-120,HoverPoint),"Socketing before next frame refuses paging");fixture.socketedItemCount=0;Hover();
    LastHover=GetTickCount64()-1000;Check(!PageWheel(-120,HoverPoint),"Stale tooltip yields native wheel");Hover();
    foreground=false;Check(!PageWheel(-120,HoverPoint),"Focus loss yields native wheel");foreground=true;Hover();
    // Install the real thread-local native hook on an invisible test-owned
    // window. Exercise the exact callback with copied native input structures;
    // never launch or inject input into the game.
    WNDCLASSW cls{};cls.lpfnWndProc=TestWindowProc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"RunewordTooltipWheelTest";
    Check(RegisterClassW(&cls)!=0,"Register test window");
    auto window=CreateWindowExW(0,cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,cls.hInstance,nullptr);
    Check(window&&AttachWheel(window)&&WheelHook&&WheelThread==GetCurrentThreadId(),"Attach actual hook only to owned UI thread");
    const auto wheelPoint=MAKELPARAM(static_cast<short>(HoverPoint.x),static_cast<short>(HoverPoint.y));
    const auto down=MAKEWPARAM(MK_CONTROL,static_cast<WORD>(-WHEEL_DELTA));
    const auto oldPage=Page;
    MOUSEHOOKSTRUCTEX input{};input.pt=HoverPoint;input.hwnd=window;input.mouseData=static_cast<DWORD>(static_cast<WORD>(-WHEEL_DELTA))<<16;
    Check(WheelProc(HC_ACTION,WM_MOUSEWHEEL,reinterpret_cast<LPARAM>(&input))==1&&Page==(oldPage+1)%Pages,"Native hook intercepts before all window procedures");
    const auto once=Page;
    WheelProc(HC_NOREMOVE,WM_MOUSEWHEEL,reinterpret_cast<LPARAM>(&input));Check(Page==once,"Peek without removal does not double-page");
    WheelProc(-1,WM_MOUSEWHEEL,reinterpret_cast<LPARAM>(&input));Check(Page==once,"Negative hook code forwards immediately");
    WheelProc(HC_ACTION,WM_MOUSEHWHEEL,reinterpret_cast<LPARAM>(&input));Check(Page==once,"Horizontal wheel remains native");
    held=false;Check(WheelProc(HC_ACTION,WM_MOUSEWHEEL,reinterpret_cast<LPARAM>(&input))!=1,"Unheld native hook yields input");
    Check(SendMessageW(window,WM_MOUSEWHEEL,down,wheelPoint)==77&&forwardedWheels==1,"Existing window procedure is never replaced");held=true;
    Check(SendMessageW(window,WM_KEYDOWN,VK_NEXT,0)==78&&forwardedKeys==1,"PageDown is now wholly native");
    StopWheel();Check(!WheelWindow&&!WheelHook,"Cleanup removes the native hook");
    Check(SendMessageW(window,WM_MOUSEWHEEL,down,wheelPoint)==77&&forwardedWheels==2,"After removal original wheel procedure is intact");
    WheelStopping=false;Check(AttachWheel(window),"Hook reattachment succeeds");
    DestroyWindow(window);Check(WheelProc(HC_ACTION,WM_MOUSEWHEEL,reinterpret_cast<LPARAM>(&input))!=1,"Destroyed window refuses input");
    StopWheel();Check(!WheelWindow&&!WheelHook,"Cleanup after window destruction removes the thread hook");WheelStopping=false;
    UnregisterClassW(cls.lpszClassName,cls.hInstance);
    Check(ParseSettings("[settings]\nmodifier=\"Shift\"\npage_size=4\nenabled=false\n[iht]\nexclude=true\n[other]\nvalue=7").modifier==VK_SHIFT,"Config and foreign/IHT sections");
    Check(ParseSettings("[iht]\nexclude=false").enabled,"Both IHT boolean values accepted");
    bool rejected{}; try { (void)ParseSettings("[settings]\npage_size=0"); } catch(...) {rejected=true;} Check(rejected,"Invalid settings refused");
    std::vector<Candidate> localized{{"a","\xc3\xbf" "c1Spirit\n", "\xc3\xa9 + \xe6\x97\xa5",true}};
    const auto result=Render(localized,0,4,4096); Check(result.find("c1")==result.npos && result.find("\xee\x81\xbe" "2Spirit ")!=result.npos,"Provider colors cannot override status");
    Check(Render(localized,0,8,4).empty(),"Short buffer fails closed without cutting UTF8");
    Check(Plain("\xee\x81\xbe" "1Native\xff" "c2 + \xc3\xbf" "c3Legacy")=="Native + Legacy","All supported upstream color forms are stripped");
    // Five synthetic two-rune recipes must fit on one page.
    std::vector<Candidate> spear{{"b","Bloody","Mal Rune + Shael Rune",false},{"h","Hatred","Io Rune + Thul Rune",false},
        {"j","Jealousy","Tal Rune + Eld Rune",true},{"s","Strength","Amn Rune + Tir Rune",false},{"w","Wind","Sur Rune + El Rune",false}};
    const auto compact=Render(spear,0,Settings{}.pageSize,65536);
    Check(std::count(compact.begin(),compact.end(),'\n')==4 && compact.find("1 / 2")==compact.npos && compact.find("Wind")!=compact.npos,"All five spear recipes fit on one page without a footer");
    Check(compact.find("Bloody\xee\x81\xbe" "0: Mal Rune + Shael Rune")!=compact.npos,"Name and ordered runes occupy one line with white rune text");
    Check(compact.find("\xc3\xbf" "c")==compact.npos && compact.find("\xff" "c")==compact.npos,"Literal legacy color codes cannot reach tooltip output");
    auto six=spear;six.push_back({"six","Sixth recipe","El Rune + Eld Rune",false});
    const auto second=Render(six,1,Settings{}.pageSize,65536);
    Check(second.find("Sixth recipe")!=second.npos&&second.find("Bloody")==second.npos&&second.find("2 / 2")!=second.npos,"Six recipes split into five plus one with correct paging");
    const auto wideSize=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,compact.c_str(),-1,nullptr,0);
    Check(wideSize>0,"Native controls and localized names remain valid UTF8");
    std::wstring wide(static_cast<std::size_t>(wideSize),L'\0');
    Check(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,compact.c_str(),-1,wide.data(),wideSize)==wideSize,"Decode actual service payload to native UTF16");
    Check(wide.starts_with(L"\ue07e" L"1Bloody\ue07e" L"0: Mal Rune + Shael Rune")&&wide.find(L"\u00ff" L"c")==wide.npos,"Native UTF16 payload uses the game's U+E07E controls, never visible U+00FF-c text");
    const auto tsv=[](std::initializer_list<std::initializer_list<const char*>> rows){std::string text;for(const auto& row:rows){bool first=true;for(const auto* cell:row){if(!first)text+='\t';text+=cell;first=false;}text+='\n';}return text;};
    const auto words=tsv({{"Name","*Rune Name","complete","itype1","etype1","Rune1","Rune2","Rune3","Rune4","Rune5","Rune6"},
        {"RW_A","First","1","weap","club","r01","r02","","","",""},
        {"RW_B","Second","1","swor","","r02","r01","","","",""},
        {"RW_C","Disabled","0","weap","","r01","r02","","","",""}});
    const auto types=tsv({{"Code","Equiv1","Equiv2"},{"weap","",""},{"mele","weap",""},{"swor","mele",""},{"club","mele",""},{"rune","",""}});
    const auto weapons=tsv({{"type","code","name","namestr","quest"},{"swor","crs","Crystal Sword","crs",""},{"club","clb","Club","clb",""}});
    const auto armor=tsv({{"code","type"}});
    const auto misc=tsv({{"code","type","name","namestr"},{"r01","rune","El Rune","r01"},{"r02","rune","Eld Rune","r02"}});
    TxtCatalog txt;txt.Parse(words,types,weapons,armor,misc);
    const auto literal=[](const std::string&,const std::string& value){return value;};
    const auto matched=txt.Match(D2RL::Items::MakeItemCode("crs"),2,literal);
    Check(txt.Ready()&&matched.size()==2,"TXT inherited-type matches and disabled recipes");
    Check(matched[0].runes=="El Rune + Eld Rune"&&matched[1].runes=="Eld Rune + El Rune","TXT exact rune order and names");
    Check(!matched[0].statusKnown&&!matched[0].stored,"TXT catalog never invents collection status");
    Check(txt.Match(D2RL::Items::MakeItemCode("clb"),2,literal).empty(),"TXT excluded subtype veto");
    Check(txt.Match(D2RL::Items::MakeItemCode("crs"),3,literal).empty(),"TXT exact socket count");
    Check(txt.Match(D2RL::Items::MakeItemCode("xxx"),2,literal).empty(),"TXT unknown base is omitted");
    const auto neutral=Render(matched,0,5,65536);
    Check(neutral.starts_with("\xee\x81\xbe" "4First\xee\x81\xbe" "0: El Rune + Eld Rune")&&neutral.find("\xee\x81\xbe" "1")==neutral.npos&&neutral.find("\xee\x81\xbe" "2")==neutral.npos,"TXT names use runeword gold with white runes and no invented red/green status");
    Check(ParseSettings("[settings]\ntxt_directory='E:\\Mods #1\\excel' # comment\n").txtDirectory=="E:\\Mods #1\\excel","Quoted TXT path preserves hashes and literal Windows separators");
    Check(ParseSettings("[settings]\ntxt_directory=\"E:\\\\Mods\\\\excel\"\n").txtDirectory=="E:\\Mods\\excel","Escaped basic-string TXT path");
    FallbackCatalog=txt;Provider=nullptr;Communication=nullptr;fixture.code=D2RL::Items::MakeItemCode("crs");Config.pageSize=5;FallbackReported=false;
    Check(Hover().find("\xee\x81\xbe" "4First")!=std::string::npos,"No Grail service uses gold TXT names through the real tooltip callback");
    D2RL::LocalizationService local{.serviceSize=D2RL::LocalizationServiceSize,.serviceVersion=D2RL::LocalizationService::AbiVersion,.getStringByKey=Localized};
    LocalizationApi=&local;Check(Hover().find("Localized first")!=std::string::npos,"Active game localization overrides developer TXT comments");LocalizationApi=nullptr;
    Provider=&hints;emitted=0;Check(Hover().empty(),"Authoritative successful empty Grail result never falls back to conflicting TXT");emitted=2;
    Check(Hover().find("\xee\x81\xbe" "1Word 0")!=std::string::npos,"Compatible Grail service regains live storage colors");
    bool invalidTxt{};try{txt.Parse("Name\tName\n",types,weapons,armor,misc);}catch(...){invalidTxt=true;}Check(invalidTxt&&!txt.Ready(),"Malformed TXT clears readiness and refuses stale recipes");
    std::string txtError;Check(!txt.Load(L"__missing_runeword_tooltip_fixture__",txtError)&&!txtError.empty(),"Missing TXT reports actionable failure without writes");
    if(argc==2){
        TxtCatalog active;Check(active.Load(std::filesystem::path(argv[1]),txtError),txtError.c_str());
        Check(active.Ready(),"Supplied matching TXT directory loads without game-specific recipe assumptions");
    }
    D2RL::PluginCommunicationService communication{.serviceSize=D2RL::PluginCommunicationServiceSize,.serviceVersion=1,.acquireService=Acquire,.releaseService=Release};
    Communication=&communication;Provider=nullptr;NextAcquire=0;missingProvider=true;published.enumerate=Enumerate;
    Check(!AcquireProvider()&&ProviderWarning,"Missing provider fails closed with warning");
    Check(!AcquireProvider()&&acquisitions==1,"Unavailable provider retries are bounded");
    missingProvider=false;malformedProvider=true;NextAcquire=0;
    Check(!AcquireProvider()&&releases==1,"Malformed service version releases its lease");
    malformedProvider=false;NextAcquire=0;Check(AcquireProvider()&&Provider==&published,"Late-loaded provider acquisition uses the exact contract");
    D2RLoaderUnloadPlugin();Check(releases==2&&!Provider&&!Acquired.handle,"Consumer unload releases the provider dependency");
    std::cout << checks << " tooltip runtime checks passed\n";
}
