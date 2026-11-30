#ifndef MARKING_LIBRARY_DIALOG_H
#define MARKING_LIBRARY_DIALOG_H
#include "settings_model.h"
#include "async_dialog.h"
#include "editor_dataflow.h"

namespace marking
{
inline Bool EditSavedSubmenu(AsyncDialog& owner, const Settings& settings, const Slot& source, std::function<Bool(const Slot&)> accept);

enum CloseChoice { kCancelClose = 0, kSaveClose, kDiscardClose };
class UnsavedDialog : public GeDialog
{
    Int32 _language = 0;
    Bool _childEditor = false;
    CloseChoice _choice = kCancelClose;
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    explicit UnsavedDialog(Int32 language, Bool childEditor = false) : _language(language), _childEditor(childEditor) {}
    CloseChoice Choice() const { return _choice; }
    Bool CreateLayout() override
    {
        SetTitle(T("未保存的修改", "Unsaved Changes"));
        GroupBorderSpace(16, 16, 16, 16); GroupSpace(8, 12);
        AddStaticText(0, BFH_LEFT, 0, 0, _childEditor ?
            T("当前编辑窗口有未确认的修改，是否应用到上一级草稿后关闭？",
              "This editor has unconfirmed changes. Apply them to the parent draft before closing?") :
            T("菜单设置有未保存的修改，是否保存并应用后关闭？",
              "Menu settings have unsaved changes. Save and apply before closing?"), 0);
        GroupBegin(10, BFH_LEFT, 3, 1, String(), 0);
        AddButton(5001, BFH_LEFT, 160, 0, _childEditor ? T("确定并关闭", "Apply and Close") : T("保存并应用", "Save and Apply"));
        AddButton(5002, BFH_LEFT, 130, 0, _childEditor ? T("放弃修改", "Discard") : T("不保存", "Don't Save"));
        AddButton(IDC_CANCEL, BFH_LEFT, 130, 0, T("取消", "Cancel"));
        GroupEnd();
        return true;
    }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == 5001) { _choice = kSaveClose; Close(true); }
        else if (id == 5002) { _choice = kDiscardClose; Close(true); }
        else if (id == IDC_CANCEL) Close(false);
        return true;
    }
};

class LibraryDialog : public AsyncDialog
{
    std::vector<Slot> _library, _initialLibrary;
    Settings _settings;
    std::vector<Int32> _keys;
    Int32 _nextKey = 1;
    Int32 _language = 0;
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
    String Name(const Slot& slot, Int32 language) const
    {
        String name = SlotName(slot, language);
        return name.GetLength() > 32 ? name.SubStr(0, 31) + String("…") : name;
    }
    void BuildRows()
    {
        if (_library.empty())
        {
            AddStaticText(0, BFH_LEFT, 0, 0, T("还没有保存的二级菜单组合。", "No saved submenu groups yet."), 0);
            return;
        }
        GroupBegin(11, BFH_SCALEFIT | BFV_TOP, 5, 0, String(), 0); GroupSpace(12, 8);
        for (const String& title : {T("中文名称", "Chinese Name"), T("英文名称", "English Name"), T("子项数", "Items"), T("修改预设", "Edit Preset"), T("移除", "Remove")})
            AddStaticText(0, BFH_SCALEFIT, 0, 0, title, 0);
        for (Int32 i = 0; i < static_cast<Int32>(_library.size()); ++i)
        {
            AddStaticText(0, BFH_SCALEFIT | BFV_CENTER, 180, 0, Name(_library[i], 1), 0);
            AddStaticText(0, BFH_SCALEFIT | BFV_CENTER, 220, 0, Name(_library[i], 2), 0);
            AddStaticText(0, BFH_LEFT | BFV_CENTER, 60, 0, String::IntToString(static_cast<Int32>(_library[i].children.size())), 0);
            AddButton(2000 + i, BFH_LEFT, 120, 0, T("修改预设…", "Edit Preset…"));
            AddButton(1000 + i, BFH_LEFT, 100, 0, T("删除", "Delete"));
        }
        GroupEnd();
    }
public:
    explicit LibraryDialog(const Settings& settings)
        : _library(settings.submenuLibrary), _initialLibrary(settings.submenuLibrary), _settings(settings), _language(settings.language)
    {
        DialogLanguage(settings.language);
        for (size_t i = 0; i < _library.size(); ++i) _keys.push_back(_nextKey++);
    }
    const std::vector<Slot>& Library() const { return _library; }
    Bool CreateLayout() override
    {
        SetTitle(T("管理二级菜单组合", "Manage Saved Submenus"));
        GroupBorderSpace(12, 12, 12, 12); GroupSpace(0, 8);
        AddStaticText(0, BFH_LEFT, 0, 0, T("删除只移除组合库条目；菜单中已使用的独立副本仍可继续使用。确定后返回设置窗口点击“保存并应用”。",
            "Deleting removes the library entry while copies placed in menus remain intact. Confirm, then Save and Apply in Settings."), 0);
        AddButton(3000, BFH_LEFT, 160, 0, T("新增预设…", "New Preset…"));
        ScrollGroupBegin(9, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ, SizePix(280), SizePix(160));
        GroupBegin(10, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0); GroupBorderSpace(4, 4, 4, 4); BuildRows(); GroupEnd();
        GroupEnd();
        AddStaticText(3001, BFH_SCALEFIT, 0, 0, String(), 0);
        GroupBegin(12, BFH_LEFT | BFV_BOTTOM, 2, 1, String(), 0);
        AddButton(IDC_OK, BFH_LEFT, 130, 0, T("确定", "OK"));
        AddButton(IDC_CANCEL, BFH_LEFT, 130, 0, T("取消", "Cancel"));
        GroupEnd();
        return true;
    }
    Bool AskClose() override
    {
        if (IsFinishing()) return false;
        if (!ChildrenFinished()) return true;
        if (SameLibrary(_initialLibrary, _library)) { ShutdownChildren(); PrepareClose(); return false; }
        UnsavedDialog question(_language, true);
        question.Open(DLG_TYPE::MODAL, 0, -1, -1, 560, 130);
        if (question.Choice() == kCancelClose) return true;
        if (question.Choice() == kSaveClose) return !Finish(true);
        ShutdownChildren(); PrepareClose(); return false;
    }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_OK) Finish(true);
        else if (id == IDC_CANCEL) Finish(false);
        else if (id == 3000 || (id >= 2000 && id < 2000 + static_cast<Int32>(_library.size())))
        {
            const Bool adding = id == 3000; const Int32 index = id - 2000;
            if (adding && _library.size() >= kMaxLibraryMenus) { SetString(3001, T("预设最多保存 64 项。", "The library holds up to 64 presets.")); return true; }
            Slot source; source.action = kSubmenu; source.autoName = false;
            if (!adding) source = _library[index];
            const Int32 key = adding ? 0 : _keys[index];
            EditSavedSubmenu(*this, _settings, source, [this, adding, key, source](const Slot& result)
            {
                Int32 target = -1;
                if (!adding)
                {
                    for (Int32 n = 0; n < static_cast<Int32>(_keys.size()); ++n) if (_keys[n] == key) { target = n; break; }
                    if (target < 0 || EncodeSlot(_library[target]) != EncodeSlot(source)) return EditorConflict(_language);
                }
                if (!SaveLibraryEntry(_library, target, result))
                {
                    MessageDialog(T("未更新：中英文名称与已有预设重复、配置无效或预设库已满。",
                        "Not updated: duplicate Chinese/English name, invalid configuration, or full library."));
                    return false;
                }
                if (adding) _keys.push_back(_nextKey++);
                SetString(3001, T("预设草稿已更新，确定后在主窗口保存。", "Preset draft updated. Confirm, then save in the main window."));
                LayoutFlushGroup(10); BuildRows(); LayoutChanged(10);
                return true;
            });
        }
        else if (id >= 1000 && id < 1000 + static_cast<Int32>(_library.size()))
        {
            RemoveSavedSubmenu(_library, id - 1000);
            _keys.erase(_keys.begin() + id - 1000);
            LayoutFlushGroup(10); BuildRows(); LayoutChanged(10);
        }
        return true;
    }
};
}
#endif
