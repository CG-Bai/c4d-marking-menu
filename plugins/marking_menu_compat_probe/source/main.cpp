// One-shot, silent, read-only checks for the user's authorized 2026 host.
// No startup dialogs, scene edits, preference writes or command execution.
#include "c4d.h"
#include "c4d_messagedata.h"
#include "../../c4d_marking_menu/source/configuration_file.h"
#include "../../c4d_marking_menu/source/menu_edit_buffer.h"
#include "../../c4d_marking_menu/source/name_fields.h"
#include "../../c4d_marking_menu/source/command_search.h"
#include "../../c4d_marking_menu/source/editor_dataflow.h"
#include <fstream>
#include <string>
using namespace cinema;
namespace
{
void RunTests()
{
    using namespace marking;
    const char* path="D:/Codex/Cinema 4D Shortcut Key/build/runtime-v0.14.1-2026.txt";
    int failures=0; std::string report;
    const auto check=[&](Bool okay,const char* message)
    { report+=okay ? "PASS: " : "FAIL: "; report+=message; report+="\n"; if (!okay) ++failures; std::ofstream(path,std::ios::binary)<<report; };
    BaseContainer before; const BaseContainer* world=GetWorldPluginData(kSettingsId); if (world) before=*world;
    check(API_VERSION>=2026000 && API_VERSION<2027000,"checks compiled only for the authorized Cinema 4D 2026");
    Settings defaults; Defaults(defaults);
    BaseContainer encoded; Encode(defaults,encoded);
    check(kSchema==11 && EncodedConfigurationValid(encoded),"four mode banks encode as valid schema 11");
    Bool defaultsSame=true;
    for (Int32 m=0;m<kModeCount;++m) for (Int32 p=0;p<3;++p) defaultsSame=defaultsSame && EncodeProfile(ModeMenu(defaults,m,p))==EncodeProfile(defaults.profiles[p]);
    check(defaultsSame && defaults.profiles[0].extras.size()==8 && defaults.profiles[1].extras.size()==5 && defaults.profiles[2].extras.size()==6,"captured three menus become identical defaults in all four modes");
    Settings decoded; Decode(encoded,decoded); BaseContainer roundtrip; Encode(decoded,roundtrip);
    check(roundtrip==encoded,"all four banks and stable IDs survive normalization unchanged");
    for (Int32 schema:{1,2,3,4,5,6,10})
    {
        BaseContainer old=BuiltInConfiguration(); old.SetInt32(1,schema);
        Settings imported; Decode(old,imported); Bool equal=true;
        for (Int32 m=0;m<kModeCount;++m) for (Int32 p=0;p<3;++p) equal=equal && EncodeProfile(ModeMenu(imported,m,p))==EncodeProfile(imported.profiles[p]);
        check(equal,"legacy flat configurations initialize every mode without dropping bindings");
    }
    for (Int32 schema:{7,8,9})
    {
        BaseContainer old=BuiltInConfiguration(); old.SetInt32(1,schema);
        for (Int32 m=0;m<(schema==7 ? 4 : 5);++m)
        {
            BaseContainer bank;
            for (Int32 p=0;p<3;++p) { Profile menu=defaults.profiles[p]; menu.slots[0].action=14039+m; bank.SetContainer(100+p,EncodeProfile(menu)); }
            old.SetContainer(100+m,bank);
        }
        Settings imported; Decode(old,imported); Bool preserved=EncodedConfigurationValid(old);
        for (Int32 m=0;m<kModeCount;++m) preserved=preserved && ModeMenu(imported,m,0).slots[0].action==14039+m;
        check(preserved,"legacy mode configurations preserve all independent banks");
    }
    Settings source=defaults;
    ModeMenu(source,kPointMode,0).slots[0].action=14039;
    ModeMenu(source,kEdgeMode,0).slots[0].action=12098;
    ModeMenu(source,kPointMode,0).slots[0].labelEn="Point Name"_s;
    ModeMenu(source,kEdgeMode,0).slots[0].labelEn="Edge Name"_s;
    MenuEditBuffer editor; editor.Load(source); editor.selected=(1<<kPointMode)|(1<<kEdgeMode);
    EditorSnapshot snapshot; snapshot.Capture(source,editor);
    editor.selected=kEveryModeMask; check(!snapshot.Changed(source,editor),"changing mode selection alone does not prompt to save");
    editor.selected=(1<<kPointMode)|(1<<kEdgeMode);
    Slot extra; extra.action=14039; check(editor.Add(0,extra,kMaxExtraButtons),"batch lower-button addition succeeds");
    Settings applied; editor.BuildApplied(source,applied);
    check(ModeMenu(applied,0,0).slots[0].action==14039 && ModeMenu(applied,1,0).slots[0].action==12098,"batch addition preserves differing radial bindings");
    check(ModeMenu(applied,0,0).extras.size()==9 && ModeMenu(applied,1,0).extras.size()==9 && ModeMenu(applied,2,0).extras.size()==8,"batch addition affects only chosen modes");
    check(snapshot.Changed(source,editor),"batch edits are detected before save");
    editor.Apply(0,{0,0},[](Slot& item){item.label="Shared Chinese Name"_s; item.autoName=false;});
    editor.BuildApplied(source,applied);
    check(ModeMenu(applied,0,0).slots[0].labelEn=="Point Name"_s && ModeMenu(applied,1,0).slots[0].labelEn=="Edge Name"_s,"single language changes preserve other language differences");
    check(ModeMenu(source,0,0).extras.size()==8,"draft edits never mutate the saved settings source");
    const Int32 shared=ModeMenu(applied,0,0).extras.back().uid;
    std::reverse(ModeMenu(applied,1,0).extras.begin(),ModeMenu(applied,1,0).extras.end());
    BaseContainer data; Encode(applied,data); Settings restored; Decode(data,restored); BaseContainer afterData; Encode(restored,afterData);
    check(data==afterData && ModeMenu(restored,1,0).extras.front().uid==shared,"separate ordering and shared IDs survive a saved configuration roundtrip");
    editor.Load(restored); editor.Apply(0,{-1,shared},[](Slot& item){item.action=12098;}); editor.BuildApplied(restored,applied);
    check(ModeMenu(applied,0,0).extras.back().action==12098 && ModeMenu(applied,1,0).extras.front().action==12098,"after reload lower-button patches follow identity rather than position");
    const Filename file("D:/Codex/Cinema 4D Shortcut Key/build/validation-v0.14.1.c4dmenu"_s);
    Settings portable; const Bool io=ExportConfiguration(file,applied) && ImportConfiguration(file,portable);
    BaseContainer portableData,appliedData; Encode(portable,portableData); Encode(applied,appliedData);
    check(io && portableData==appliedData,"actual HyperFile export/import preserves every mode, name, style, submenu and ID");
    ButtonStyle initial=defaults.style,edited=initial,target=initial;
    target.background=Vector(0.8,0.1,0.2); edited.fontSize=24; ApplyStyleChanges(initial,edited,target);
    check(target.fontSize==24 && target.background==Vector(0.8,0.1,0.2),"changing font size preserves another mode's different button color");
    Slot preset; preset.action=kSubmenu; preset.label="New Preset"_s; preset.labelEn="English"_s; preset.children.push_back(extra);
    std::vector<Slot> library;
    check(SaveLibraryEntry(library,-1,preset) && library.size()==1,"preset manager can create a new preset");
    Slot placed=library[0]; preset.label="Renamed Preset"_s; preset.children.push_back(extra); preset.columns=4;
    check(SaveLibraryEntry(library,0,preset) && library.size()==1 && library[0].columns==4 && library[0].children.size()==2,"editing a preset updates its existing entry even after rename");
    check(placed.children.size()==1 && placed.label=="New Preset"_s,"editing a library preset preserves already placed independent copies");
    {
        MenuEditBuffer background; background.Load(defaults); background.selected=3;
        const CapturedMenuTarget<Slot> pending(background,1,{0,0});
        background.selected=1<<kObjectMode;
        check(pending.Valid(background,[](const Slot& first,const Slot& current){ return EncodeSlot(first)==EncodeSlot(current); }),
            "an asynchronous editor remains valid after mode and shortcut selection changes");
        pending.Apply(background,[](Slot& slot){ slot.label="Pending Edit"_s; slot.autoName=false; });
        check(background.menus[0][1].slots[0].label=="Pending Edit"_s && background.menus[1][1].slots[0].label=="Pending Edit"_s &&
            EncodeSlot(background.menus[kObjectMode][1].slots[0])==EncodeSlot(ModeMenu(defaults,kObjectMode,1).slots[0]),
            "asynchronous edits update their original modes without touching the currently selected mode");
        check(!pending.Valid(background,[](const Slot& first,const Slot& current){ return EncodeSlot(first)==EncodeSlot(current); }),
            "asynchronous conflicts are detected instead of silently overwriting newer edits");
        const std::vector<Slot> original={placed}; auto changed=original; changed[0].columns=4;
        auto concurrent=original; concurrent[0].label="Other Editor"_s;
        check(CanUpdateLibrary(original,changed,original),"a confirmed library edit can update an unchanged parent draft");
        check(!CanUpdateLibrary(original,changed,concurrent),"concurrent library changes are rejected before replacing the parent draft");
        check(CanUpdateLibrary(original,original,concurrent),"closing an unchanged library editor preserves newer edits from another window");
        UpdateLibrary(original,original,concurrent);
        check(concurrent[0].label=="Other Editor"_s,"unchanged nested libraries never revert newer parent edits");
        auto accepted=original; UpdateLibrary(original,changed,accepted);
        check(SameLibrary(accepted,changed),"confirmed library changes are transferred without changing independent placed copies");
        Slot different=placed; different.children.push_back(extra);
        check(!SameChildren(placed,different) && SameChildren(placed,placed),"submenu conflict checks compare the complete child content and layout");
    }
    check(!SaveLibraryEntry(library,-1,preset) && !SaveLibraryEntry(library,99,preset),"duplicate names and invalid edit indices are rejected");
    preset.label=String(); preset.labelEn=String(); check(!SaveLibraryEntry(library,-1,preset),"unnamed presets cannot be saved");
    BaseContainer invalid=encoded; invalid.RemoveData(100); check(!EncodedConfigurationValid(invalid),"missing mode banks fail validation");
    invalid=encoded; invalid.SetInt32(1,12); check(!EncodedConfigurationValid(invalid),"unsupported future configurations fail validation");
    MenuEditBuffer paused; paused.Load(source); paused.selected=0;
    EditorSnapshot pausedSnapshot; pausedSnapshot.Capture(source,paused);
    paused.Apply(0,{0,0},[](Slot& item){item.action=999999;});
    check(!paused.Add(0,extra,kMaxExtraButtons) && !pausedSnapshot.Changed(source,paused),"deselecting every edit mode preserves all bindings and disables mode-targeted changes");
    CommandCatalog catalog; catalog.Build();
    check(catalog.commands.size()>1000,"native command inventory loads safely with information, plugin and type metadata");
    const SearchCommand* optimize=nullptr; const SearchCommand* settingsCommand=nullptr;
    std::unordered_set<Int32> ids; Bool distinct=true,metadata=true,toolFound=false;
    for (const auto& entry:catalog.commands)
    {
        distinct=distinct && ids.insert(entry.id).second;
        metadata=metadata && entry.information==GetCommandHelp(entry.id) && SearchCellText(entry,kSearchId,0)==String::IntToString(entry.id);
        if (entry.type==PLUGINTYPE::TOOL) toolFound=true;
        if (entry.id==14039) optimize=&entry;
        if (entry.id==kSettingsId) settingsCommand=&entry;
    }
    check(distinct && metadata,"all search rows keep their real command ID and native help text without duplicate IDs");
    Bool historyExcluded=true; const SearchCommand* stitch=nullptr;
    for (const auto& entry:catalog.commands)
    {
        historyExcluded=historyExcluded && !IsToolHistoryCommand(entry.id);
        if (entry.id==ID_MODELING_STITCHANDSEW_TOOL) stitch=&entry;
    }
    check(IsToolHistoryCommand(ID_LASTTOOL_START) && IsToolHistoryCommand(ID_LASTTOOL_END) &&
        !IsToolHistoryCommand(ID_LASTTOOL_START-1) && !IsToolHistoryCommand(ID_LASTTOOL_END+1),
        "tool-history filtering covers exactly the SDK-defined slot range");
    check(historyExcluded,"recent-tool history slots are excluded from the fixed command catalog");
    check(stitch && stitch->type==PLUGINTYPE::TOOL && stitch->id==450000011,
        "Stitch and Sew retains its stable tool ID and actual Tool type instead of a wrapper Command type");
    Bool historyQueryEmpty=true;
    for (Int32 index:catalog.Filter("1021385"_s)) if (catalog.commands[index].id==1021385) historyQueryEmpty=false;
    check(historyQueryEmpty,"numeric search does not reintroduce dynamic history slot 1021385");
    Bool stableQuery=false;
    for (Int32 index:catalog.Filter("450000011"_s)) if (catalog.commands[index].id==450000011) stableQuery=true;
    check(stableQuery,"numeric search still finds the stable Stitch and Sew tool");
    check(optimize && optimize->information.IsPopulated() && SearchCellText(*optimize,kSearchName,2).IsPopulated(),"Optimize exposes a command name and native information");
    check(settingsCommand && settingsCommand->plugin.IsPopulated() && settingsCommand->type==PLUGINTYPE::COMMAND,"registered plugin commands expose their real module name and command type");
    check(toolFound && CommandTypeName(PLUGINTYPE::TOOL,2)=="Tool"_s && CommandTypeName(PLUGINTYPE::TOOL,1)=="工具"_s,"registered tools are distinguished from commands with bilingual type labels");
    const auto contains=[&](const String& query,Int32 id)
    { for (Int32 index:catalog.Filter(query)) if (catalog.commands[index].id==id) return true; return false; };
    check(contains("14039"_s,14039) && contains("优化"_s,14039) && contains("OPTIMIZE"_s,14039),"ID and Chinese/English name search remain available");
    check(settingsCommand && contains(settingsCommand->plugin,kSettingsId),"plugin module text is searchable");
    check(catalog.Filter("no_such_command_metadata_83bda7"_s).empty(),"unmatched searches produce an empty result set");
    check(catalog.Filter(String()).size()==catalog.commands.size(),"clearing a query restores the complete inventory");
    const size_t oldCount=catalog.commands.size(); catalog.Build();
    check(oldCount==catalog.commands.size(),"refresh rebuilds the full catalog without stale metadata or duplicate rows");
    CommandSearchTree callbacks;
    check(!callbacks.GetFirst(nullptr,nullptr) && !callbacks.GetNext(nullptr,nullptr,nullptr) &&
        !callbacks.GetPred(nullptr,nullptr,nullptr) && callbacks.GetId(nullptr,nullptr,nullptr)==0 &&
        callbacks.GetName(nullptr,nullptr,nullptr).IsEmpty(),"detached tree callbacks safely handle empty roots during refresh and close");
    report+="INFO: Search catalog count: "+std::to_string(catalog.commands.size())+"\n";
    const BaseContainer* worldAfter=GetWorldPluginData(kSettingsId);
    check(world ? worldAfter && *worldAfter==before : !worldAfter,"all integration checks leave user preferences unchanged");
    report+=failures ? "RESULT: FAILED\n" : "RESULT: PASSED\n"; std::ofstream(path,std::ios::binary)<<report;
}
class SilentChecks : public MessageData
{
    Bool _done=false;
public:
    Int32 GetTimer() override { return 1500; }
    Bool CoreMessage(Int32 id,const BaseContainer&) override
    { if (id==MSG_TIMER && !_done) { _done=true; RunTests(); } return true; }
};
}
Bool MARKING_CINEMA_SCOPE PluginStart()
{ return RegisterMessagePlugin(1000004,"Marking Menu One-shot Silent Checks"_s,0,NewObjClear(SilentChecks)); }
void MARKING_CINEMA_SCOPE PluginEnd() {}
Bool MARKING_CINEMA_SCOPE PluginMessage(Int32 id,void*) { return id==C4DPL_INIT_SYS ? g_resource.Init() : false; }
