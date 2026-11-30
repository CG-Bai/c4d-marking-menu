#ifndef MARKING_BUTTON_FUNCTION_CLIPBOARD_H
#define MARKING_BUTTON_FUNCTION_CLIPBOARD_H
#include <utility>

namespace marking
{
// A function includes its names and editable submenu content, but never the
// destination button's identity or its own appearance override.
template<class Item> void AssignButtonFunction(const Item& source,Item& target)
{
    target.action=source.action; target.subId=source.subId;
    target.label=source.label; target.labelEn=source.labelEn; target.autoName=source.autoName;
    target.columns=source.columns; target.children=source.children;
}
template<class Item> class ButtonFunctionClipboard
{
    Item _value;
    bool _ready=false;
public:
    const Item* Value() const { return _ready ? &_value : nullptr; }
    void Copy(const Item& source)
    { Item snapshot; AssignButtonFunction(source,snapshot); _value=std::move(snapshot); _ready=true; }
    template<class IsSubmenu> bool CanPaste(bool allowSubmenus,IsSubmenu isSubmenu) const
    { return _ready && (allowSubmenus || !isSubmenu(_value.action)); }
    bool Paste(Item& destination) const
    { if (!_ready) return false; AssignButtonFunction(_value,destination); return true; }
};
}
#endif
