#include "../plugins/c4d_marking_menu/source/mode_edit_logic.h"
#include <cstdio>
#include <string>

struct Item
{
    int uid=0,action=0,style=0;
    std::string zh,en;
    std::vector<int> children;
};
struct Menu { bool enabled=true; Item slots[8]; std::vector<Item> extras; };
int main()
{
    using namespace marking;
    int failures=0;
    const auto check=[&](bool okay,const char* message){ if (!okay) { std::printf("FAIL: %s\n",message); ++failures; } };
    BatchMenuStore<Menu,Item> editor;
    for (int m=0;m<kModeCount;++m) for (int p=0;p<3;++p)
    {
        editor.menus[m][p].slots[0].action=100+m;
        editor.menus[m][p].slots[4].action=200+m;
        editor.menus[m][p].slots[2].action=300;
        editor.menus[m][p].slots[6].action=400;
        editor.menus[m][p].slots[0].en="mode "+std::to_string(m);
    }
    editor.selected=(1<<kPointMode)|(1<<kEdgeMode);
    check(editor.Mixed(0,{0,0},[](const Item& a,const Item& b){return a.action==b.action;}),"different upper functions are mixed");
    check(!editor.Mixed(0,{2,0},[](const Item& a,const Item& b){return a.action==b.action;}),"identical right functions are common");
    Item added; added.action=14039; added.zh="Optimize";
    check(editor.Add(0,added,32),"append to both selected modes");
    const int uid=editor.menus[0][0].extras[0].uid;
    for (int m=0;m<kModeCount;++m)
    {
        check(editor.menus[m][0].slots[0].action==100+m && editor.menus[m][0].slots[4].action==200+m,"adding preserves differing upper and lower radial functions");
        check(editor.menus[m][0].extras.size()==(m<2 ? 1u : 0u),"addition leaves unselected modes untouched");
    }
    check(editor.menus[1][0].extras[0].uid==uid,"added copies share one stable identity");
    editor.Apply(0,{0,0},[](Item& item){ item.zh="My label"; });
    check(editor.menus[0][0].slots[0].action==100 && editor.menus[1][0].slots[0].action==101,"renaming mixed functions preserves both command bindings");
    check(editor.menus[0][0].slots[0].en=="mode 0" && editor.menus[1][0].slots[0].en=="mode 1","single-language patch preserves differing other-language values");
    for (int mask=1;mask<=kEveryModeMask;++mask)
    {
        auto copy=editor; copy.selected=mask;
        copy.Apply(0,{6,0},[](Item& item){item.action=999;});
        for (int m=0;m<kModeCount;++m)
        {
            check(copy.menus[m][0].slots[6].action==((mask & (1<<m)) ? 999 : 400),"all 15 selection masks patch only selected modes");
            check(copy.menus[m][1].slots[6].action==400 && copy.menus[m][2].slots[6].action==400,"other mouse shortcuts are isolated");
            check(copy.menus[m][0].slots[0].action==100+m,"unrelated mixed rows are preserved");
        }
    }
    {
        auto paused=editor; paused.selected=0;
        paused.Apply(0,{0,0},[](Item& item){item.action=12345;});
        check(!paused.Add(0,added,32),"no selected modes cannot add a lower button");
        paused.Remove(0,{-1,uid}); paused.Move(0,{-1,uid},-1);
        for (int m=0;m<kModeCount;++m)
        {
            check(paused.menus[m][0].slots[0].action==editor.menus[m][0].slots[0].action,"no selected modes cannot modify a radial binding");
            check(paused.menus[m][0].extras.size()==editor.menus[m][0].extras.size(),"no selected modes cannot remove or add existing copies");
        }
    }
    Item unique; unique.uid=99; unique.action=500;
    editor.menus[1][0].extras.insert(editor.menus[1][0].extras.begin(),unique);
    check(editor.Rows(0).size()==10,"union retains shared and mode-specific rows without using row indices");
    check(editor.Present(0,{-1,99})==(1<<kEdgeMode),"unique lower button reports only its owning mode");
    editor.Apply(0,{-1,uid},[](Item& item){item.action=600;});
    check(editor.menus[0][0].extras[0].action==600 && editor.menus[1][0].extras[1].action==600,"shared button edits follow identity despite different row positions");
    check(editor.menus[1][0].extras[0].action==500,"mode-specific row does not receive its neighbor's patch");
    editor.Move(0,{-1,uid},-1);
    check(editor.menus[0][0].extras[0].uid==uid && editor.menus[1][0].extras[0].uid==uid,"moving applies separately within each existing list");
    editor.Remove(0,{-1,uid});
    check(editor.menus[0][0].extras.empty() && editor.menus[1][0].extras.size()==1 && editor.menus[1][0].extras[0].uid==99,"removal retains unrelated unique buttons");
    editor.menus[1][0].extras.resize(32);
    check(!editor.Add(0,added,32) && editor.menus[0][0].extras.empty(),"one full target prevents a partial multi-mode addition");
    editor.selected=kEveryModeMask;
    for (int m=0;m<kModeCount;++m)
    {
        editor.menus[m][0].extras.clear();
        for (int i=0;i<32;++i) { Item item; item.uid=1+m*32+i; editor.menus[m][0].extras.push_back(item); }
    }
    check(editor.Rows(0).size()==136,"maximum union contains all 128 different lower buttons plus 8 radial rows");
    check(editor.NextUid()==129,"new identity is above every mode's existing identities");
    auto copied=editor; copied.menus[0][0].extras[0].children.push_back(12);
    check(editor.menus[0][0].extras[0].children.empty(),"draft submenu copies do not mutate saved sources");
    {
        auto asynchronous=editor; asynchronous.selected=3;
        const CapturedMenuTarget<Item> twoModes(asynchronous,1,{0,0});
        asynchronous.selected=1<<kObjectMode;
        twoModes.Apply(asynchronous,[](Item& item){ item.style=654; });
        check(asynchronous.menus[0][1].slots[0].style==654 && asynchronous.menus[1][1].slots[0].style==654 &&
            asynchronous.menus[kObjectMode][1].slots[0].style==0 && asynchronous.menus[0][0].slots[0].style==0,
            "captured batch edits keep their original mode mask and mouse shortcut after switching both");
        asynchronous.selected=3;
        const ModeRow pendingRow={-1,1};
        const CapturedMenuTarget<Item> pending(asynchronous,0,pendingRow);
        asynchronous.selected=1<<kObjectMode;
        asynchronous.Move(0,{-1,97},1);
        check(pending.Valid(asynchronous,[](const Item& a,const Item& b){ return a.action==b.action; }),"pending editor stays valid after selecting another mode");
        pending.Apply(asynchronous,[](Item& item){ item.style=321; });
        check(asynchronous.menus[0][0].extras[0].style==321 && asynchronous.menus[kObjectMode][0].extras[0].style==0,
            "non-modal completion updates its captured modes and shortcut, not the current selection");
        asynchronous.selected=1;
        asynchronous.Move(0,pendingRow,1);
        pending.Apply(asynchronous,[](Item& item){ item.style=456; });
        check(asynchronous.menus[0][0].extras[1].uid==1 && asynchronous.menus[0][0].extras[1].style==456,
            "non-modal completion follows button identity after reordering");
        asynchronous.Find(0,pendingRow,0)->action=999;
        check(!pending.Valid(asynchronous,[](const Item& a,const Item& b){ return a.action==b.action; }),
            "concurrent edits to the same field are detected before applying a pending editor");
        asynchronous.Remove(0,pendingRow);
        check(!pending.Valid(asynchronous,[](const Item&,const Item&){ return true; }),"deleted targets invalidate a pending editor");
        asynchronous.menus[0][0].extras.clear();
        check(asynchronous.Add(0,Item(),32),"add after closing or removing an earlier target");
        const int issued=asynchronous.menus[0][0].extras.back().uid;
        asynchronous.Remove(0,{-1,issued}); asynchronous.Add(0,Item(),32);
        check(asynchronous.menus[0][0].extras.back().uid>issued,"deleted button identities are not reused within an editing session");
    }
    std::printf("Mode selection, mixed values, field patches and stable lower-button identities: %s\n",failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
