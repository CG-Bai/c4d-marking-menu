// Silent local integration checks. Never included in the release package.
#include "c4d.h"
#include "c4d_resource.h"
#include "c4d_messagedata.h"
#include "../../c4d_marking_menu/source/configuration_file.h"
#include "../../c4d_marking_menu/source/menu_edit_buffer.h"
#include "../../c4d_marking_menu/source/function_picker.h"
#include "../../c4d_marking_menu/source/name_fields.h"
#include <fstream>
#include <string>
using namespace cinema;
namespace
{
constexpr const char* kReport="D:/Codex/Cinema 4D Shortcut Key/build/runtime_v0.8.1.txt";
void RunTests()
{
    using namespace marking;
    Int32 failures=0; std::string report;
    const auto check=[&](Bool okay,const char* message)
    { report+=okay ? "PASS: " : "FAIL: "; report+=message; report+="\n"; if (!okay) ++failures; std::ofstream(kReport,std::ios::binary)<<report; };
    check(CleanCommandName(String()).IsEmpty(),"empty native command names are safe to clean");
    check(ActionName(2147483000,1).IsEmpty(),"unregistered command IDs safely produce an empty name");
    check(CleanCommandName("#$1 #$20 Rigid Body..."_s)=="Rigid Body"_s,"registered names still remove sorting markers and suffixes");
    BaseContainer worldBefore; const BaseContainer* saved=GetWorldPluginData(kSettingsId);
    if (saved) worldBefore=*saved;
    Settings defaults; Defaults(defaults); BaseContainer defaultData; Encode(defaults,defaultData);
    check(EncodedConfigurationValid(defaultData) && defaultData.GetInt32(1)==10,"new portable format contains three unified shortcut menus");
    check(defaults.deadZone==30 && defaults.radius==100 && defaults.delay==140 && defaults.language==0,"captured current global settings become factory defaults");
    check(defaults.profiles[0].extras.size()==8 && defaults.profiles[1].extras.size()==5 && defaults.profiles[2].extras.size()==6 && defaults.submenuLibrary.size()==1,"captured lower buttons and saved submenu library are retained");
    check(defaults.profiles[2].slots[0].action==14039 && defaults.profiles[2].slots[2].action==431000015 && defaults.profiles[1].slots[6].action==-36,"captured shortcut bindings become reset defaults");
    Settings same; Decode(defaultData,same); BaseContainer sameData; Encode(same,sameData);
    check(sameData==defaultData,"factory defaults survive normalization and configuration roundtrip");
    if (saved && (saved->GetInt32(1)==9 || saved->GetInt32(1)==10))
    {
        Settings live; Decode(*saved,live); BaseContainer liveData; Encode(live,liveData);
        check(liveData==defaultData,"complete live saved configuration matches embedded defaults after legacy migration");
    }
    for (Int32 schema:{7,8,9})
    {
        BaseContainer legacy=defaultData; legacy.SetInt32(1,schema);
        for (Int32 m=0;m<(schema==7 ? 4 : 5);++m)
        {
            BaseContainer bank;
            for (Int32 p=0;p<3;++p)
            {
                Profile menu=defaults.profiles[p]; if (m!=kObjectMode) menu.slots[0].action=12098;
                bank.SetContainer(100+p,EncodeProfile(menu));
            }
            legacy.SetContainer(100+m,bank);
        }
        Settings migrated; Decode(legacy,migrated); BaseContainer migratedData; Encode(migrated,migratedData);
        check(EncodedConfigurationValid(legacy) && migratedData==defaultData,"legacy mode banks migrate the complete object fallback bank to unified menus");
    }
    BaseContainer old=defaultData; old.SetInt32(1,6); Settings oldDecoded; Decode(old,oldDecoded);
    Bool oldKept=true; for (Int32 p=0;p<3;++p) oldKept=oldKept && EncodeProfile(oldDecoded.profiles[p])==EncodeProfile(defaults.profiles[p]);
    check(EncodedConfigurationValid(old) && oldKept,"older flat shortcut configurations retain their three menus");
    Settings source=defaults; source.style.fontSize=24; source.transparency=37;
    source.profiles[1].extras.clear(); source.submenuLibrary.clear();
    Slot group; group.action=kSubmenu; group.label="测试组合"_s; group.labelEn="Test Group"_s; group.autoName=false;
    for (Int32 i=0;i<kMaxSubmenuButtons;++i) { Slot child; child.action=14039; child.autoName=false; child.label=String("子项")+String::IntToString(i); group.children.push_back(child); }
    source.profiles[1].extras.assign(kMaxExtraButtons,group);
    check(StoreSubmenu(source,group,"测试组合"_s,"Test Group"_s),"large reusable submenu is stored");
    group.columns=4; check(StoreSubmenu(source,group,"测试组合"_s,"Updated Group"_s) && source.submenuLibrary.size()==1,"same-name reusable submenu updates in place");
    BaseContainer data; Encode(source,data); Settings decoded; Decode(data,decoded); BaseContainer decodedData; Encode(decoded,decodedData);
    check(EncodedConfigurationValid(data) && decodedData==data,"styles, names, 32 lower buttons and 128 children survive roundtrip");
    const Filename file("D:/Codex/Cinema 4D Shortcut Key/build/validation-v0.8.1.c4dmenu"_s);
    Settings imported; const Bool exported=ExportConfiguration(file,source),loaded=ImportConfiguration(file,imported);
    BaseContainer importedData; Encode(imported,importedData);
    check(exported && loaded && importedData==data,"actual portable export and import retain the entire unified configuration");
    MenuEditBuffer editor; editor.Load(source); EditorSnapshot snapshot; snapshot.Capture(source,editor);
    check(!snapshot.Changed(source,editor),"fresh unified editor has no unsaved changes");
    editor.menus[2].slots[0].action=12098; check(snapshot.Changed(source,editor),"unsaved detection includes another shortcut draft");
    Settings applied; editor.BuildApplied(source,applied);
    check(applied.profiles[2].slots[0].action==12098 && EncodeProfile(applied.profiles[1])==EncodeProfile(source.profiles[1]),"applying a shortcut change preserves the other two menus");
    check(source.profiles[2].slots[0].action!=12098,"editing does not change saved settings before apply");
    editor.Load(source); editor.pending[0]=true; check(!snapshot.Changed(source,editor),"pending flag alone does not cause an unsaved prompt");
    Settings styled=source; styled.style.corner=19; check(snapshot.Changed(styled,editor),"global style changes are detected before closing");
    Slot manual; manual.action=14039; manual.autoName=false; manual.label="我的优化"_s;
    SlotNameFields names; names.Fill(manual); const BaseContainer before=EncodeSlot(manual);
    check(!names.Read(manual,names.zh,names.en) && EncodeSlot(manual)==before,"an untouched fallback name is not materialized as an edit");
    check(names.Read(manual,"自定义"_s,names.en) && manual.labelEn.IsEmpty(),"single-language edit preserves the empty other language");
    check(names.Read(manual,String(),names.en) && manual.label.IsEmpty(),"explicitly clearing a name remains an edit");
    Settings removed=source; const BaseContainer placed=EncodeSlot(removed.profiles[1].extras[0]);
    check(RemoveSavedSubmenu(removed.submenuLibrary,0) && removed.submenuLibrary.empty() && EncodeSlot(removed.profiles[1].extras[0])==placed,"library deletion preserves already placed submenu copies");
    check(!RemoveSavedSubmenu(removed.submenuLibrary,0),"invalid library removal is rejected");
    FunctionPicker picker; picker.Build(source,true,14039); FunctionChoice choice;
    check(picker.Resolve(FIRST_POPUP_ID,choice) && choice.action==kSearchCommands,"all-command search is available at the top of the function picker");
    check(!picker.Resolve(0,choice) && !picker.Resolve(990000,choice),"cancel and category containers cannot assign commands");
    FunctionPicker childPicker; childPicker.Build(source,false,14039); Bool safe=true;
    for (const auto& item:childPicker.Choices()) safe=safe && (item.action>=0 || item.action==kSearchCommands) && item.library<0;
    check(safe,"submenu editor supports command search without nested submenu assignments");
    CommandCatalog catalog; catalog.Build();
    report+="INFO: Full command catalog count: "+std::to_string(catalog.commands.size())+"\n";
    check(catalog.commands.size()>1000,"command catalog goes beyond the preset categories");
    std::unordered_set<Int32> ids; Bool unique=true; for (const auto& item:catalog.commands) unique=unique && ids.insert(item.id).second;
    check(unique,"all-command inventory contains no duplicate IDs");
    const auto contains=[&](const String& query,Int32 id)
    { for (Int32 index:catalog.Filter(query)) if (catalog.commands[index].id==id) return true; return false; };
    check(contains("14039"_s,14039),"command ID search finds Optimize");
    check(contains("优化"_s,14039) && contains("OPTIMIZE"_s,14039),"known Chinese and English names are searchable without case sensitivity");
    check(contains("OPTIMIZE 14039"_s,14039),"multiple search words all match within one command");
    check(contains(GetCommandName(12098),12098),"a command outside preset categories is searchable by its host name");
    check(catalog.Filter("no_such_command_83c17a"_s).empty(),"no-match searches have no stale results");
    check(catalog.Filter(String()).size()==catalog.commands.size(),"empty search restores the complete command catalog");
    BaseContainer invalid=data; invalid.SetInt32(1,kSchema+1); check(!EncodedConfigurationValid(invalid),"future configuration formats are rejected");
    invalid=data; invalid.GetContainerInstanceWritable(101)->SetInt32(2,kMaxExtraButtons+1); check(!EncodedConfigurationValid(invalid),"oversized lower-button lists are rejected");
    invalid=data; invalid.GetContainerInstanceWritable(500)->SetInt32(8,kMaxSubmenuButtons+1); check(!EncodedConfigurationValid(invalid),"oversized submenu lists are rejected");
    const BaseContainer* worldAfter=GetWorldPluginData(kSettingsId);
    check(worldAfter && *worldAfter==worldBefore,"all checks leave user preferences unchanged");
    report+=failures ? "RESULT: FAILED\n" : "RESULT: PASSED\n"; std::ofstream(kReport,std::ios::binary)<<report;
}
class ModelTestMessage : public MessageData
{
    Bool _done=static_cast<Bool>(std::ifstream(kReport).good());
public:
    Int32 GetTimer() override { return _done ? 0 : 1000; }
    Bool CoreMessage(Int32 id,const BaseContainer&) override { if (id==MSG_TIMER && !_done) { _done=true; RunTests(); } return true; }
};
}
Bool cinema::PluginStart() { return RegisterMessagePlugin(1000004,"Marking Menu Silent Checks"_s,0,NewObjClear(ModelTestMessage)); }
void cinema::PluginEnd() {}
Bool cinema::PluginMessage(Int32 id,void*) { return id==C4DPL_INIT_SYS ? g_resource.Init() : false; }
