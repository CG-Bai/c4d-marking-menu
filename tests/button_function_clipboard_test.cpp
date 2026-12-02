#include "../plugins/c4d_marking_menu/source/button_function_clipboard.h"
#include "../plugins/c4d_marking_menu/source/mode_edit_logic.h"
#include <cstdio>
#include <string>
#include <vector>

struct Button
{
    int action=0,subId=0,uid=0,columns=1,style=0;
    bool autoName=true,overrideStyle=false;
    std::string label,labelEn;
    std::vector<Button> children;
};
struct Menu { int radialMask=0xFF; Button slots[8]; std::vector<Button> extras; };
int main()
{
    using namespace marking;
    int failures=0;
    const auto check=[&](bool okay,const char* message){ if (!okay) { ++failures; std::printf("FAIL: %s\n",message); } };
    const auto submenu=[](int action){ return action<0; };
    ButtonFunctionClipboard<Button> clipboard;
    Button target; target.action=123; target.uid=91; target.style=44; target.overrideStyle=true;
    check(!clipboard.Value() && !clipboard.CanPaste(true,submenu) && !clipboard.Paste(target) && target.action==123,
        "empty clipboard disables paste and leaves the destination unchanged");
    Button source; source.action=14039; source.subId=7; source.label="Chinese name"; source.labelEn="Optimize";
    source.autoName=false; source.uid=22; source.style=99; source.overrideStyle=false;
    clipboard.Copy(source); source.action=999; source.labelEn="Changed after copy";
    check(clipboard.CanPaste(false,submenu) && clipboard.Paste(target) && target.action==14039 && target.subId==7,
        "command and sub-ID use an immutable copy snapshot");
    check(target.label=="Chinese name" && target.labelEn=="Optimize" && !target.autoName,
        "bilingual names and automatic/manual naming are copied");
    check(target.uid==91 && target.style==44 && target.overrideStyle,
        "pasting preserves the destination identity and its own appearance override");
    Button group; group.action=-6; group.columns=3; group.children.push_back(source); group.children[0].action=100;
    group.children[0].style=88; group.children[0].overrideStyle=true;
    clipboard.Copy(group); group.children[0].action=200;
    check(clipboard.CanPaste(true,submenu) && !clipboard.CanPaste(false,submenu),
        "submenus can be pasted into main buttons but not unsupported third-level child entries");
    clipboard.Paste(target);
    check(target.action==-6 && target.columns==3 && target.children.size()==1 && target.children[0].action==100 &&
        target.children[0].style==88 && target.children[0].overrideStyle,
        "submenu columns, full children and child styles survive copying");
    target.children[0].action=300; Button another; clipboard.Paste(another);
    check(another.children[0].action==100 && target.children[0].action==300,
        "pasted submenu copies are independent of both source and other destinations");
    clipboard.Copy(Button()); clipboard.Paste(target);
    check(target.action==0 && target.subId==0 && target.autoName && target.children.empty() && target.uid==91 && target.style==44,
        "an explicitly copied unassigned button clears bindings without clearing appearance or identity");
    BatchMenuStore<Menu,Button> editor; editor.selected=3;
    for (int mode=0;mode<kModeCount;++mode)
    { editor.MenuAt(0,mode).slots[0].action=10+mode; editor.MenuAt(0,mode).slots[0].style=50+mode; }
    source.action=14039; clipboard.Copy(source);
    const CapturedMenuTarget<Button> captured(editor,0,{0,0});
    captured.Apply(editor,[&](Button& slot){ clipboard.Paste(slot); });
    for (int mode=0;mode<kModeCount;++mode)
        check(editor.MenuAt(0,mode).slots[0].action==(mode<2 ? 14039 : 10+mode) && editor.MenuAt(0,mode).slots[0].style==50+mode,
            "batch paste changes only selected copies and preserves each mode's independent style");
    check(editor.MenuAt(1,0).slots[0].action==0,"pasting leaves other mouse shortcuts unchanged");
    std::printf("Function clipboard snapshots, names, IDs, submenus and batch paste: %s\n",failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
