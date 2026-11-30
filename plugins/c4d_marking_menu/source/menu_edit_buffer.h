#ifndef MARKING_MENU_EDIT_BUFFER_H
#define MARKING_MENU_EDIT_BUFFER_H
#include "settings_model.h"
#include "mode_edit_logic.h"

namespace marking
{
struct MenuEditBuffer : BatchMenuStore<Profile,Slot>
{
    void Load(const Settings& saved)
    { for (Int32 m=0;m<kModeCount;++m) for (Int32 p=0;p<3;++p) menus[m][p]=ModeMenu(saved,m,p); }
    void BuildApplied(const Settings& saved,Settings& output) const
    {
        Settings result=saved;
        for (Int32 m=0;m<kModeCount;++m) for (Int32 p=0;p<3;++p) ModeMenu(result,m,p)=menus[m][p];
        output=result;
    }
};
struct EditorSnapshot
{
    BaseContainer settings;
    Bool initialized=false;
    void Capture(const Settings& draft,const MenuEditBuffer& editing)
    { Settings applied; editing.BuildApplied(draft,applied); Encode(applied,settings); initialized=true; }
    Bool Changed(const Settings& draft,const MenuEditBuffer& editing) const
    {
        if (!initialized) return false;
        Settings applied; editing.BuildApplied(draft,applied); BaseContainer current; Encode(applied,current);
        return current!=settings;
    }
};
}
#endif
