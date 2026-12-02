// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_PRIMARY_PRESET_DIALOG_H
#define MARKING_PRIMARY_PRESET_DIALOG_H
#include "settings_model.h"
#include "async_dialog.h"
#include "modern_ui.h"

namespace marking
{
class PrimaryPresetNameDialog : public AsyncDialog
{
    enum { PP_FRAME = 10, PP_HEADER, PP_BODY, PP_CARD, PP_FOOTER, PP_ZH = 20, PP_EN = 21 };
    String _zh, _en, _summary;
    Int32 _language = 0;
    Bool _renaming = false;
    ui::DialogHeaderArea _header;
    ui::DialogFooterArea _footer;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
    String DefaultHint() const
    {
        return _renaming ? T("中英文名称不能与其他已有预设重复。", "Chinese and English names must stay unique.") :
            T("同名保存将更新原预设（含全部 8 方向及下方按钮）。", "Same name updates existing preset (8 radial + lower buttons).");
    }

    void Confirm()
    {
        GetString(PP_ZH, _zh); GetString(PP_EN, _en);
        if ((!_zh.IsPopulated() && !_en.IsPopulated()) || _zh.GetLength() > 512 || _en.GetLength() > 512)
        {
            _footer.SetStatus(T("请输入中文或英文预设名称（最多 512 字）。", "Enter a Chinese or English preset name (up to 512 chars)."), true);
            return;
        }
        Finish(true);
    }

public:
    PrimaryPresetNameDialog(const String& zh, const String& en, const String& summary, Int32 language, Bool renaming)
        : _zh(zh), _en(en), _summary(summary), _language(language), _renaming(renaming)
    {
        DialogLanguage(language);
        _footer.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == IDC_OK) Confirm();
            else if (action == IDC_CANCEL) Finish(false);
        });
    }

    const String& LabelZh() const { return _zh; }
    const String& LabelEn() const { return _en; }

    Bool CreateLayout() override
    {
        const String title = _renaming ? T("重命名一级菜单预设", "Rename Primary Menu Preset") : T("保存为一级菜单预设", "Save as Primary Menu Preset");
        SetTitle(title);

        GroupBegin(PP_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(PP_FRAME, COLOR_BG, ui::kCanvas);

        _header.Sync(title, _summary, String("PRI"));
        AddUserArea(PP_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(_summary.IsPopulated() ? 54 : 44));
        AttachUserArea(_header, PP_HEADER);

        GroupBegin(PP_BODY, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(16, 14, 16, 14); GroupSpace(0, 10);
        SetDefaultColor(PP_BODY, COLOR_BG, ui::kCanvas);

        GroupBegin(PP_CARD, BFH_SCALEFIT | BFV_TOP, 2, 0, String(), ui::RoundedGroupFlag());
        GroupBorderSpace(14, 12, 14, 12); GroupSpace(12, 10);
        ui::StyleDarkCard(*this, PP_CARD, ui::kCard);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("中文名称", "Chinese Name"), 0);
        AddEditText(PP_ZH, BFH_SCALEFIT, 280);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("英文名称", "English Name"), 0);
        AddEditText(PP_EN, BFH_SCALEFIT, 280);
        GroupEnd();

        GroupEnd();

        _footer.Sync(DefaultHint(), {
            {IDC_CANCEL, T("取消", "Cancel"), false, true, 88},
            {IDC_OK, T("确定", "OK"), true, true, 96}
        });
        AddUserArea(PP_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46));
        AttachUserArea(_footer, PP_FOOTER);

        GroupEnd();
        return true;
    }

    Bool InitValues() override
    {
        SetString(PP_ZH, _zh);
        SetString(PP_EN, _en);
        Activate(Chinese(_language) ? PP_ZH : PP_EN);
        SetTimer(120);
        return true;
    }

    void Timer(const BaseContainer&) override { _footer.ClearStaleHover(); }

    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_CANCEL) Finish(false);
        else if (id == IDC_OK) Confirm();
        return true;
    }
};
}
#endif
