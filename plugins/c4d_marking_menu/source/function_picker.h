#ifndef MARKING_FUNCTION_PICKER_H
#define MARKING_FUNCTION_PICKER_H
#include "settings_model.h"
#include "command_search.h"
#include "button_function_clipboard.h"

namespace marking
{
constexpr Int32 kCopyButtonFunction = -10001, kPasteButtonFunction = -10002;
extern ButtonFunctionClipboard<Slot>* g_buttonClipboard;
struct FunctionChoice { Int32 action = 0, library = -1, subId = 0; Bool enabled = true; };

inline Bool SameButtonFunction(const Slot& first, const Slot& second)
{
    Slot left, right; AssignButtonFunction(first, left); AssignButtonFunction(second, right);
    return EncodeSlot(left) == EncodeSlot(right);
}
inline String PickerMenuTitle(const String& title, Int32 language)
{
    for (const auto& item : kNativeMenuTitles)
        if (title == String(item.symbol) || title == String(item.zh) || title == String(item.en))
            return CleanCommandName(Text(item.zh, item.en, language));
    return CleanCommandName(title);
}
inline String FunctionCaption(Int32 action, Int32 language, Int32 subId = 0)
{
    String label = ActionName(action, language);
    if (!label.IsPopulated())
    {
        if (action > 0) label = String("ID ") + String::IntToString(action);
        else label = Text("未分配", "Unassigned", language);
    }
    if (subId > 0) label += String(" #") + String::IntToString(subId);
    const Int32 limit = Chinese(language) ? 10 : 20;
    if (label.GetLength() > limit) label = label.SubStr(0, limit - 1) + String("…");
    return label + String(" ▾");
}

class FunctionPicker
{
    BaseContainer _menu;
    std::vector<FunctionChoice> _choices;
    Int32 _language = 0, _current = 0, _branch = 990000;
    Bool _allowSubmenus = true;
    Int32 Add(BaseContainer& menu, Int32 action, const String& caption, Int32 library = -1, Bool enabled = true)
    {
        const Int32 id = FIRST_POPUP_ID + static_cast<Int32>(_choices.size());
        if (id >= 980000) return 0;
        _choices.push_back({action, library, 0, enabled});
        menu.SetString(id, caption + String(enabled ? "" : "&d&") + String(library < 0 && action == _current && enabled ? "&c&" : ""));
        return id;
    }
    void NativeItems(const BaseContainer& source, BaseContainer& menu, Int32 depth = 0)
    {
        if (depth > 16) return;
        BaseContainer copy = source; BrowseContainer browse(&copy); Int32 kind = 0; GeData* data = nullptr;
        while (browse.GetNext(&kind, &data))
        {
            if (!data) continue;
            if (kind == MENURESOURCE_COMMAND)
            {
                const Int32 command = data->GetType() == DA_LONG ? data->GetInt32() :
                    (data->GetType() == DA_STRING ? NativeCommandId(data->GetString()) : 0);
                if (command > 0 && command != 100004788 && GetCommandName(command).IsPopulated())
                    Add(menu, command, ActionName(command, _language));
            }
            else if (kind == MENURESOURCE_SEPARATOR) menu.InsData(0, String());
            else if (data->GetType() == DA_CONTAINER)
            {
                const BaseContainer& children = *data->GetContainer();
                const String title = PickerMenuTitle(children.GetString(MENURESOURCE_SUBTITLE), _language);
                if (!title.IsPopulated()) { NativeItems(children, menu, depth + 1); continue; }
                BaseContainer nested; nested.SetString(1, title); const size_t before = _choices.size();
                NativeItems(children, nested, depth + 1);
                if (_choices.size() > before) menu.SetContainer(_branch++, nested);
            }
        }
    }
    BaseContainer Category(const Settings& settings, const NativeMenuPreset& preset)
    {
        BaseContainer category; category.SetString(1, CleanCommandName(Text(preset.zh, preset.en, _language)));
        if (_allowSubmenus)
        {
            Add(category, preset.action, Text("使用整个二级菜单", "Use Entire Submenu", _language));
            category.InsData(0, String());
        }
        const size_t firstCommand = _choices.size();
        if (preset.action == -17)
        {
            for (const auto& tag : kNativeMenus) if (tag.action <= -18 && tag.action >= -30)
            {
                const size_t before = _choices.size(); BaseContainer nested = Category(settings, tag);
                if (_allowSubmenus || _choices.size() > before) category.SetContainer(_branch++, nested);
            }
        }
        else
        {
            BaseContainer native;
            for (const String& resource : {String("M_EDITOR"), String("M_OBJECT_MANAGER"), String("M_VIEW_WINDOW")})
                if (const BaseContainer* root = GetMenuResource(resource))
                    if (FindNativeMenu(*root, preset, native)) { NativeItems(native, category); break; }
        }
        // Include registered fields and commands absent from the host menu.
        for (const Slot& slot : PresetButtons(preset.action))
        {
            Bool exists = false;
            for (size_t i = firstCommand; i < _choices.size(); ++i) if (_choices[i].action == slot.action) { exists = true; break; }
            if (!exists) Add(category, slot.action, ActionName(slot.action, _language));
        }
        return category;
    }
public:
    void Build(const Settings& settings, Bool allowSubmenus, Int32 current, Bool copyable = true)
    {
        _menu = BaseContainer(); _choices.clear(); _branch = 990000;
        _language = settings.language; _current = current; _allowSubmenus = allowSubmenus;
        Add(_menu, kSearchCommands, Text("搜索全部命令…", "Search All Commands…", _language));
        Add(_menu, kEnterCommandId, Text("输入命令 ID…", "Enter Command ID…", _language));
        _menu.InsData(0, String());
        Add(_menu, kCopyButtonFunction, Text("复制功能", "Copy Function", _language) +
            (copyable ? String() : Text("（多个值）", " (Multiple Values)", _language)), -1, copyable && g_buttonClipboard);
        const Bool pasteable = g_buttonClipboard && g_buttonClipboard->CanPaste(allowSubmenus, [](Int32 action) { return IsSubmenu(action); });
        Add(_menu, kPasteButtonFunction, Text("粘贴功能", "Paste Function", _language), -1, pasteable);
        _menu.InsData(0, String());
        Add(_menu, 0, Text("未分配", "Unassigned", _language));
        if (allowSubmenus) Add(_menu, kSubmenu, Text("自定义二级菜单", "Custom Submenu", _language));

        BaseContainer modes;
        modes.SetString(1, Text("编辑模式切换", "Edit Mode Switch", _language));
        for (const auto& modePreset : kModePresets)
            Add(modes, modePreset.action, Text(modePreset.zh, modePreset.en, _language));
        _menu.SetContainer(_branch++, modes);

        _menu.InsData(0, String());
        for (const auto& preset : kNativeMenus)
        {
            if (preset.action <= -18 && preset.action >= -30) continue;
            const size_t before = _choices.size(); BaseContainer category = Category(settings, preset);
            if (allowSubmenus || _choices.size() > before) _menu.SetContainer(_branch++, category);
        }
        if (allowSubmenus && !settings.submenuLibrary.empty())
        {
            _menu.InsData(0, String()); BaseContainer library;
            library.SetString(1, Text("二级菜单组合", "Saved Submenus", _language));
            for (Int32 i = 0; i < static_cast<Int32>(settings.submenuLibrary.size()); ++i)
                Add(library, kSubmenu, SlotName(settings.submenuLibrary[i], _language), i);
            _menu.SetContainer(_branch++, library);
        }
    }
    const BaseContainer& Menu() const { return _menu; }
    const std::vector<FunctionChoice>& Choices() const { return _choices; }
    Bool Resolve(Int32 id, FunctionChoice& choice) const
    {
        const Int32 index = id - FIRST_POPUP_ID;
        if (index < 0 || index >= static_cast<Int32>(_choices.size())) return false;
        if (!_choices[index].enabled) return false;
        choice = _choices[index]; return true;
    }
    Bool Open(GeDialog& dialog, const Settings& settings, Bool allowSubmenus, Int32 current, FunctionChoice& choice, Bool copyable = true)
    {
        Build(settings, allowSubmenus, current, copyable);
        // Synthetic IDs and no EXECUTECOMMANDS flag: choosing assigns a function.
        const Int32 selected = ShowPopupMenu(dialog.Get(), MOUSEPOS, MOUSEPOS, _menu, POPUP_RIGHT | POPUP_ALLOW_FILTERING);
        if (!Resolve(selected, choice)) return false;
        return true; // Search / Command ID dialogs are owned asynchronous children of the calling editor.
    }
};
}
#endif
