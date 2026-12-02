#ifndef MARKING_COMMAND_SEARCH_H
#define MARKING_COMMAND_SEARCH_H
#include "settings_model.h"
#include "async_dialog.h"
#include "search_ranking.h"
#include "customgui_listview.h"
#include "lib_iconcollection.h"
#include "operatingsystem.h"
#include <unordered_set>
#ifdef DrawText
#undef DrawText
#endif
#include "modern_ui.h"

namespace marking
{
constexpr Int32 kSearchCommands = -10000;
constexpr Int32 kEnterCommandId = -10003;
enum SearchColumn { kSearchIcon = 1, kSearchName, kSearchInformation, kSearchPlugin, kSearchType, kSearchId };

inline Int32 SearchColumnWidth(Int32 column)
{
    const Int32 widths[] = {30, 230, 330, 150, 110, 100};
    return column >= kSearchIcon && column <= kSearchId ? widths[column - 1] : 100;
}
inline std::string ToUtf8StdString(const String& text)
{
    if (!text.IsPopulated()) return {};
    iferr (auto bytes = static_cast<const maxon::String&>(text).GetCString()) { return {}; }
    return bytes.GetFirst() ? std::string(bytes.GetFirst(), static_cast<size_t>(bytes.GetCount())) : std::string();
}
inline String CommandTypeName(PLUGINTYPE type, Int32 language)
{
    switch (type)
    {
        case PLUGINTYPE::TOOL: return Text("工具", "Tool", language);
        case PLUGINTYPE::OBJECT: return Text("对象", "Object", language);
        case PLUGINTYPE::TAG: return Text("标签", "Tag", language);
        case PLUGINTYPE::MATERIAL: return Text("材质", "Material", language);
        case PLUGINTYPE::SHADER: return Text("着色器", "Shader", language);
        case PLUGINTYPE::VIDEOPOST: return Text("渲染效果", "Render Effect", language);
        default: return Text("命令", "Command", language);
    }
}
inline String CommandPluginName(BasePlugin* plugin)
{
    if (!plugin) return String();
    Filename file = plugin->GetFilename(); if (!file.GetString().IsPopulated()) return String();
    file.SetSuffix(String());
    return file.GetFileString();
}
inline Bool IsToolHistoryCommand(Int32 id)
{
    return id >= ID_LASTTOOL_START && id <= ID_LASTTOOL_END;
}
inline BasePlugin* SearchCommandPlugin(Int32 id)
{
    // A tool can also have a command/node registration with the same ID.
    // ANY can return that wrapper; prefer the actual tool for its metadata.
    if (BasePlugin* tool = FindPlugin(id, PLUGINTYPE::TOOL)) return tool;
    return FindPlugin(id, PLUGINTYPE::ANY);
}
struct SearchCommand
{
    Int32 id = 0;
    String name, zh, en, information, plugin;
    std::string idLower, zhLower, enLower, hostLower, metaLower, helpLower;
    PLUGINTYPE type = PLUGINTYPE::COMMAND;
};
inline String SearchCellText(const SearchCommand& command, Int32 column, Int32 language)
{
    switch (column)
    {
        case kSearchName: return Chinese(language) ? command.zh : command.en;
        case kSearchInformation: return command.information;
        case kSearchPlugin: return command.plugin;
        case kSearchType: return CommandTypeName(command.type, language);
        case kSearchId: return String::IntToString(command.id);
        default: return String();
    }
}
class CommandCatalog
{
    std::unordered_set<Int32> _seen;
    void Add(Int32 id)
    {
        // Recent-tool slots change names and targets as the user works. They
        // are history shortcuts, not additional fixed commands to assign.
        if (id <= 0 || id == 100004788 || IsToolHistoryCommand(id) || !_seen.insert(id).second) return;
        const String raw = GetCommandName(id);
        if (!raw.IsPopulated()) return;
        const String name = CleanCommandName(raw);
        if (!name.IsPopulated()) return;
        SearchCommand command;
        command.id = id;
        command.name = name;
        command.zh = ActionName(id, 1);
        command.en = ActionName(id, 2);
        command.information = GetCommandHelp(id);
        if (BasePlugin* plugin = SearchCommandPlugin(id))
        {
            command.type = plugin->GetPluginType();
            command.plugin = CommandPluginName(plugin);
        }
        command.idLower = std::to_string(id);
        command.zhLower = ToUtf8StdString(command.zh.ToLower());
        command.enLower = ToUtf8StdString(command.en.ToLower());
        command.hostLower = ToUtf8StdString(name.ToLower());
        command.metaLower = ToUtf8StdString((command.plugin + String(" ") +
            CommandTypeName(command.type, 1) + String(" ") + CommandTypeName(command.type, 2)).ToLower());
        command.helpLower = ToUtf8StdString(command.information.ToLower());
        commands.push_back(std::move(command));
    }
    void Collect(const BaseContainer& source, Int32 depth = 0)
    {
        if (depth > 32) return;
        BaseContainer copy = source; BrowseContainer browse(&copy); Int32 id = 0; GeData* data = nullptr;
        while (browse.GetNext(&id, &data))
        {
            if (!data) continue;
            Add(id);
            if (data->GetType() == DA_CONTAINER) Collect(*data->GetContainer(), depth + 1);
            else if (data->GetType() == DA_LONG) Add(data->GetInt32());
            else if (data->GetType() == DA_STRING) Add(NativeCommandId(data->GetString()));
        }
    }
public:
    std::vector<SearchCommand> commands;
    void Build()
    {
        commands.clear(); _seen.clear();
        commands.reserve(3072); _seen.reserve(4096);
        // Use the host command/layout inventory, including commands outside
        // our preset categories. Resolve names but never execute commands.
        BaseContainer inventory;
        HostCommandInventory(inventory);
        Collect(inventory);
        AutoAlloc<AtomArray> plugins;
        if (plugins && FilterPluginList(*plugins, PLUGINTYPE::ANY, true))
            for (Int32 i = 0; i < plugins->GetCount(); ++i)
                if (BasePlugin* plugin = static_cast<BasePlugin*>(plugins->GetIndex(i))) Add(plugin->GetID());
        for (const auto& item : kNativeCommandAliases) Add(item.id);
        for (const auto& item : kPresets) Add(item.action);
        std::sort(commands.begin(), commands.end(), [](const SearchCommand& a, const SearchCommand& b)
        {
            const Int compared = a.name.LexCompare(b.name);
            return compared == 0 ? a.id < b.id : compared < 0;
        });
    }
    std::vector<Int32> Filter(const String& query, Int32 language = 0) const
    {
        const std::string utf8Query = ToUtf8StdString(query.ToLower());
        const std::vector<std::string> tokens = SplitSearchTokens(utf8Query);
        const Bool useZh = Chinese(language);

        struct RankedMatch { Int32 index; int score; };
        std::vector<RankedMatch> ranked;
        ranked.reserve(commands.size());
        for (Int32 i = 0; i < static_cast<Int32>(commands.size()); ++i)
        {
            const SearchCommand& cmd = commands[i];
            const std::string& primary = useZh ? cmd.zhLower : cmd.enLower;
            const std::string& secondary = useZh ? cmd.enLower : cmd.zhLower;
            const int score = ScoreSearchFields(tokens, cmd.idLower, primary, secondary, cmd.hostLower, cmd.metaLower, cmd.helpLower);
            if (score > 0) ranked.push_back({i, score});
        }
        std::sort(ranked.begin(), ranked.end(), [&](const RankedMatch& a, const RankedMatch& b)
        {
            if (a.score != b.score) return a.score > b.score;
            const SearchCommand& left = commands[a.index];
            const SearchCommand& right = commands[b.index];
            const String& leftName = useZh ? left.zh : left.en;
            const String& rightName = useZh ? right.zh : right.en;
            const Int cmp = leftName.LexCompare(rightName);
            return cmp == 0 ? left.id < right.id : cmp < 0;
        });
        std::vector<Int32> matches;
        matches.reserve(ranked.size());
        for (const auto& item : ranked) matches.push_back(item.index);
        return matches;
    }
};

inline CommandCatalog* g_sharedCatalog = nullptr;
inline const CommandCatalog& SharedCommandCatalog(Bool forceRebuild = false)
{
    if (!g_sharedCatalog)
    {
        g_sharedCatalog = NewObjClear(CommandCatalog);
        if (g_sharedCatalog) g_sharedCatalog->Build();
    }
    else if (forceRebuild)
    {
        g_sharedCatalog->Build();
    }
    static const CommandCatalog kEmpty;
    return g_sharedCatalog ? *g_sharedCatalog : kEmpty;
}

struct CommandSearchRow { Int32 position = 0, commandIndex = 0; };
class CommandSearchDialog;
class CommandSearchTree : public TreeViewFunctions
{
public:
    void* GetFirst(void* root, void*) override;
    void* GetDown(void*, void*, void*) override { return nullptr; }
    void* GetNext(void* root, void*, void* item) override;
    void* GetPred(void* root, void*, void* item) override;
    Bool IsSelected(void* root, void*, void* item) override;
    Bool IsOpened(void*, void*, void*) override { return false; }
    void Select(void* root, void*, void* item, Int32 mode) override;
    String GetName(void* root, void*, void* item) override;
    Int GetId(void* root, void*, void* item) override;
    // Return only a sensible minimum width so TREEVIEW_RESIZE_HEADER + SetColumnWidthUser
    // allow the user to freely widen or narrow any column divider.
    Int32 GetColumnWidth(void*, void*, void*, Int32 column, GeUserArea*) override { return column == kSearchIcon ? 28 : 48; }
    Int32 GetLineHeight(void*, void*, void*, Int32, GeUserArea* area) override { return area ? Max(22, area->DrawGetFontHeight() + 6) : 22; }
    void DrawCell(void* root, void*, void* item, Int32 column, DrawInfo* info, const GeData& background) override;
    String GetBubbleHelp(void* root, void*, void* item, Int32 column, MouseInfo*) override;
    Int32 DoubleClick(void* root, void*, void* item, Int32, MouseInfo*) override;
    Bool HeaderClick(void* root, void*, Int32 column, Int32 channel, Bool doubleClick, Int32 mouseX, Int32 mouseY, GeUserArea* ua) override;
    Int32 GetDragType(void*, void*, void*) override { return NOTOK; }
};

class CommandSearchDialog : public AsyncDialog
{
    friend class CommandSearchTree;
    enum { CS_FRAME = 10, CS_HEADER, CS_BODY, CS_SEARCH_CARD, CS_FOOTER, SEARCH = 20, RESULTS = 21, REFRESH = 24 };
    const CommandCatalog* _catalog = nullptr;
    TreeViewCustomGui* _tree = nullptr;
    CommandSearchTree _functions;
    std::vector<CommandSearchRow> _rows;
    Int32 _language = 0, _selected = -1, _command = 0;
    Int32 _sortColumn = 0; // 0 = relevance / default name order.
    Bool _sortAscending = true;
    String _detail;
    ui::DialogHeaderArea _header;
    ui::DialogFooterArea _footer;
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
    void RefreshFooter()
    {
        const Bool canUse = _catalog && _selected >= 0 && _selected < static_cast<Int32>(_rows.size());
        _footer.Sync(_detail, {
            {REFRESH, T("刷新列表", "Refresh"), false, true, 92},
            {IDC_CANCEL, T("取消", "Cancel"), false, true, 84},
            {IDC_OK, T("使用此功能", "Use Function"), true, canUse, 116}
        });
        _footer.Redraw();
    }
    const SearchCommand* Entry(void* item) const
    {
        if (!item || !_catalog) return nullptr;
        const Int32 index = static_cast<CommandSearchRow*>(item)->commandIndex;
        return index >= 0 && index < static_cast<Int32>(_catalog->commands.size()) ? &_catalog->commands[index] : nullptr;
    }
    void UpdateHeaders()
    {
        if (!_tree) return;
        const String baseTitles[] = {T("图标", "Icon"), T("名称", "Name"), T("信息", "Information"), T("插件", "Plugin"), T("类型", "Type"), "ID"_s};
        for (Int32 column = kSearchIcon; column <= kSearchId; ++column)
        {
            String label = baseTitles[column - 1];
            if (_sortColumn == column) label += _sortAscending ? " ▲"_s : " ▼"_s;
            _tree->SetHeaderText(column, label);
        }
    }
    void SortMatches(std::vector<Int32>& matches) const
    {
        if (!_catalog || _sortColumn < kSearchName || _sortColumn > kSearchId) return;
        std::sort(matches.begin(), matches.end(), [&](Int32 leftIdx, Int32 rightIdx)
        {
            const SearchCommand& a = _catalog->commands[leftIdx];
            const SearchCommand& b = _catalog->commands[rightIdx];
            Int cmp = 0;
            if (_sortColumn == kSearchId) cmp = a.id < b.id ? -1 : (a.id > b.id ? 1 : 0);
            else cmp = SearchCellText(a, _sortColumn, _language).LexCompare(SearchCellText(b, _sortColumn, _language));
            if (cmp == 0) cmp = a.id < b.id ? -1 : (a.id > b.id ? 1 : 0);
            return _sortAscending ? cmp < 0 : cmp > 0;
        });
    }
    void Detach()
    {
        if (!_tree) return;
        // The GUI must release cached row/focus pointers before a filter or
        // refresh reallocates the vectors backing the native tree callbacks.
        _tree->SetFocusItem(nullptr); _tree->SetRoot(nullptr, &_functions, nullptr);
    }
    void PrepareClose() override { Detach(); _tree = nullptr; }
    void Fill()
    {
        Detach();
        if (!_catalog) _catalog = &SharedCommandCatalog(false);
        String query; GetString(SEARCH, query);
        std::vector<Int32> matches = _catalog->Filter(query, _language);
        SortMatches(matches);
        _rows.clear(); _rows.reserve(matches.size()); _selected = -1;
        for (Int32 index : matches) _rows.push_back({static_cast<Int32>(_rows.size()), index});
        UpdateHeaders();
        if (_tree)
        {
            _tree->SetRoot(this, &_functions, this); _tree->Refresh();
            if (!_rows.empty()) _tree->MakeVisible(&_rows.front());
        }
        const String badge = String::IntToString(static_cast<Int32>(_rows.size())) + String(" / ") +
            String::IntToString(static_cast<Int32>(_catalog->commands.size()));
        _header.Sync(T("搜索全部命令", "Search All Commands"),
            T("支持按名称、ID、插件或说明过滤；点击表头可排序，双击结果直接应用。", "Filter by name, ID, plugin, or info. Click headers to sort; double-click to apply."), badge);
        _header.Redraw();
        _detail = T("选择一项后点“使用此功能”，或双击结果。", "Select a result and click Use Function, or double-click.");
        RefreshFooter();
    }
    void ToggleHeaderSort(Int32 column)
    {
        if (column < kSearchName || column > kSearchId) return;
        if (_sortColumn == column) _sortAscending = !_sortAscending;
        else { _sortColumn = column; _sortAscending = true; }
        Fill();
    }
    void Select(Int32 position)
    {
        _selected = position;
        if (!_catalog || _selected < 0 || _selected >= static_cast<Int32>(_rows.size())) { _selected = -1; RefreshFooter(); return; }
        const auto& command = _catalog->commands[_rows[_selected].commandIndex];
        _detail = SearchCellText(command, kSearchName, _language) + String("  ·  ") +
            CommandTypeName(command.type, _language) + String("  ·  ID ") + String::IntToString(command.id);
        RefreshFooter();
    }
    void Accept()
    {
        if (!_catalog || _selected < 0 || _selected >= static_cast<Int32>(_rows.size())) return;
        _command = _catalog->commands[_rows[_selected].commandIndex].id;
        Finish(true);
    }
public:
    explicit CommandSearchDialog(Int32 language) : _language(language)
    {
        DialogLanguage(language);
        _footer.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == IDC_CANCEL) { Detach(); _tree = nullptr; Finish(false); }
            else if (action == IDC_OK) Accept();
            else if (action == REFRESH) { Detach(); _catalog = &SharedCommandCatalog(true); Fill(); }
        });
    }
    void DestroyWindow() override { _tree = nullptr; }
    Int32 Value() const { return _command; }
    Bool CreateLayout() override
    {
        SetTitle(T("搜索全部命令", "Search All Commands"));
        GroupBegin(CS_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(CS_FRAME, COLOR_BG, ui::kCanvas);

        AddUserArea(CS_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(54));
        AttachUserArea(_header, CS_HEADER);

        GroupBegin(CS_BODY, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(12, 10, 12, 10); GroupSpace(0, 8);
        SetDefaultColor(CS_BODY, COLOR_BG, ui::kCanvas);

        GroupBegin(CS_SEARCH_CARD, BFH_SCALEFIT | BFV_TOP, 2, 1, String(), ui::RoundedGroupFlag());
        GroupBorderSpace(12, 8, 12, 8); GroupSpace(10, 0);
        ui::StyleDarkCard(*this, CS_SEARCH_CARD, ui::kCard);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("关键词 / 命令 ID", "Query / ID"), 0);
        AddEditText(SEARCH, BFH_SCALEFIT, 400);
        GroupEnd();

        BaseContainer properties;
        properties.SetBool(TREEVIEW_BORDER, true); properties.SetBool(TREEVIEW_HIDE_LINES, true);
        properties.SetBool(TREEVIEW_NO_MULTISELECT, true); properties.SetBool(TREEVIEW_HAS_HEADER, true);
        properties.SetBool(TREEVIEW_RESIZE_HEADER, true); properties.SetBool(TREEVIEW_FIXED_LAYOUT, true);
        properties.SetBool(TREEVIEW_NOAUTOCOLUMNS, true); properties.SetBool(TREEVIEW_ALTERNATE_BG, true);
        properties.SetBool(TREEVIEW_CURSORKEYS, true); properties.SetBool(TREEVIEW_NOENTERRENAME, true);
        properties.SetBool(TREEVIEW_NO_DELETE, true);
        _tree = static_cast<TreeViewCustomGui*>(AddCustomGui(RESULTS, CUSTOMGUI_TREEVIEW, String(),
            BFH_SCALEFIT | BFV_SCALEFIT, SizePix(280), SizePix(160), properties));
        if (!_tree) return false;
        BaseContainer columns;
        for (Int32 column = kSearchIcon; column <= kSearchId; ++column) columns.SetInt32(column, column == kSearchName ? LV_USERTREE : LV_USER);
        _tree->SetLayout(6, columns);
        for (Int32 column = kSearchIcon; column <= kSearchId; ++column) _tree->SetColumnWidthUser(column, SearchColumnWidth(column));
        UpdateHeaders();
        GroupEnd(); // CS_BODY

        AddUserArea(CS_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46));
        AttachUserArea(_footer, CS_FOOTER);
        GroupEnd();
        return true;
    }
    Bool InitValues() override
    {
        _catalog = &SharedCommandCatalog(false);
        Fill(); Activate(SEARCH); SetTimer(120); return true;
    }
    void Timer(const BaseContainer&) override { _footer.ClearStaleHover(); }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_CANCEL) { Detach(); _tree = nullptr; Finish(false); }
        else if (id == IDC_OK) Accept();
        else if (id == SEARCH) { _sortColumn = 0; Fill(); }
        else if (id == REFRESH) { Detach(); _catalog = &SharedCommandCatalog(true); Fill(); }
        return true;
    }
};

class CommandIdDialog : public AsyncDialog
{
    enum { CID_FRAME = 10, CID_HEADER, CID_BODY, CID_CARD, CID_FOOTER, CID_ACTION = 20, CID_SUBID = 21 };
    Int32 _language = 0, _action = 0, _subId = 0;
    ui::DialogHeaderArea _header;
    ui::DialogFooterArea _footer;
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
    void RefreshPreview()
    {
        GetInt32(CID_ACTION, _action);
        GetInt32(CID_SUBID, _subId);
        _action = Max(0, _action);
        _subId = Max(0, _subId);
        String resolvedText;
        Bool valid = true;
        if (_action == 0)
        {
            resolvedText = T("0 = 未分配", "0 = Unassigned");
        }
        else if (_action == kCustom)
        {
            resolvedText = T("命令 ID 1 为内部保留值，请输入实际 C4D 命令 ID。", "Command ID 1 is reserved. Enter a valid Command ID.");
            valid = false;
        }
        else
        {
            const String resolved = ActionName(_action, _language);
            if (resolved.IsPopulated())
            {
                resolvedText = T("识别到功能：", "Resolved: ") + resolved;
                if (BasePlugin* plugin = SearchCommandPlugin(_action))
                    resolvedText += String(" (") + CommandTypeName(plugin->GetPluginType(), _language) + String(")");
            }
            else
            {
                resolvedText = T("当前 C4D 未注册此 ID（仍可保存，便于兼容已装对应插件的环境）。",
                    "Not registered in this C4D instance (still saveable for environments with that plugin).");
            }
        }
        _footer.Sync(resolvedText, {
            {IDC_CANCEL, T("取消", "Cancel"), false, true, 84},
            {IDC_OK, T("确定", "OK"), true, valid, 94}
        });
        _footer.Redraw();
    }
public:
    CommandIdDialog(Int32 action, Int32 subId, Int32 language)
        : _language(language), _action(action > kCustom ? action : 0), _subId(Max(0, subId))
    {
        DialogLanguage(language);
        _footer.SetClickHandler([this](Int32 actionId, Int32)
        {
            if (actionId == IDC_CANCEL) Finish(false);
            else if (actionId == IDC_OK) { RefreshPreview(); if (_action != kCustom) Finish(true); }
        });
    }
    Int32 Action() const { return _action; }
    Int32 SubId() const { return _subId; }
    Bool CreateLayout() override
    {
        const String title = T("输入命令 ID", "Enter Command ID");
        SetTitle(title);

        GroupBegin(CID_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(CID_FRAME, COLOR_BG, ui::kCanvas);

        _header.Sync(title, T("可直接绑定命令 ID 与可选子 ID（支持第三方插件命令）。",
            "Bind an explicit Command ID and optional Sub-ID (supports third-party plugins)."), String("ID"));
        AddUserArea(CID_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(54));
        AttachUserArea(_header, CID_HEADER);

        GroupBegin(CID_BODY, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(16, 14, 16, 14);
        SetDefaultColor(CID_BODY, COLOR_BG, ui::kCanvas);

        GroupBegin(CID_CARD, BFH_SCALEFIT | BFV_TOP, 4, 1, String(), ui::RoundedGroupFlag());
        GroupBorderSpace(14, 12, 14, 12); GroupSpace(12, 0);
        ui::StyleDarkCard(*this, CID_CARD, ui::kCard);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("命令 ID", "Command ID"), 0);
        AddEditNumberArrows(CID_ACTION, BFH_LEFT, 130);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("子 ID", "Sub-ID"), 0);
        AddEditNumberArrows(CID_SUBID, BFH_LEFT, 95);
        GroupEnd();

        GroupEnd(); // CID_BODY

        AddUserArea(CID_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46));
        AttachUserArea(_footer, CID_FOOTER);
        GroupEnd();
        return true;
    }
    Bool InitValues() override
    {
        SetInt32(CID_ACTION, _action, 0, 2147483000);
        SetInt32(CID_SUBID, _subId, 0, 1000000);
        RefreshPreview(); SetTimer(120);
        return true;
    }
    void Timer(const BaseContainer&) override { _footer.ClearStaleHover(); }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_CANCEL) Finish(false);
        else if (id == IDC_OK) { RefreshPreview(); if (_action != kCustom) Finish(true); }
        else if (id == CID_ACTION || id == CID_SUBID) RefreshPreview();
        return true;
    }
};

inline void* CommandSearchTree::GetFirst(void* root, void*)
{
    if (!root) return nullptr;
    auto& rows = static_cast<CommandSearchDialog*>(root)->_rows;
    return rows.empty() ? nullptr : &rows.front();
}
inline void* CommandSearchTree::GetNext(void* root, void*, void* item)
{
    if (!root || !item) return nullptr;
    auto& rows = static_cast<CommandSearchDialog*>(root)->_rows; const Int32 next = static_cast<CommandSearchRow*>(item)->position + 1;
    return next >= 0 && next < static_cast<Int32>(rows.size()) ? &rows[next] : nullptr;
}
inline void* CommandSearchTree::GetPred(void* root, void*, void* item)
{
    if (!root || !item) return nullptr;
    auto& rows = static_cast<CommandSearchDialog*>(root)->_rows; const Int32 previous = static_cast<CommandSearchRow*>(item)->position - 1;
    return previous >= 0 && previous < static_cast<Int32>(rows.size()) ? &rows[previous] : nullptr;
}
inline Bool CommandSearchTree::IsSelected(void* root, void*, void* item)
{
    return root && item && static_cast<CommandSearchDialog*>(root)->_selected == static_cast<CommandSearchRow*>(item)->position;
}
inline void CommandSearchTree::Select(void* root, void*, void* item, Int32 mode)
{
    if (!root) return;
    auto* dialog = static_cast<CommandSearchDialog*>(root);
    dialog->Select(item && mode != SELECTION_SUB ? static_cast<CommandSearchRow*>(item)->position : -1);
    if (dialog->_tree) dialog->_tree->Refresh();
}
inline String CommandSearchTree::GetName(void* root, void*, void* item)
{
    if (!root) return String();
    auto* dialog = static_cast<CommandSearchDialog*>(root); const SearchCommand* entry = dialog->Entry(item);
    return entry ? SearchCellText(*entry, kSearchName, dialog->_language) : String();
}
inline Int CommandSearchTree::GetId(void* root, void*, void* item)
{
    if (!root) return 0;
    const SearchCommand* entry = static_cast<CommandSearchDialog*>(root)->Entry(item); return entry ? entry->id : 0;
}
inline void CommandSearchTree::DrawCell(void* root, void*, void* item, Int32 column, DrawInfo* info, const GeData& background)
{
    if (!root || !info || !info->frame || info->width <= 0 || info->height <= 0) return;
    auto* dialog = static_cast<CommandSearchDialog*>(root); const SearchCommand* entry = dialog->Entry(item);
    if (!entry) return;
    GeUserArea* area = info->frame;
    if (column == kSearchIcon)
    {
        IconData icon;
        if (!GetIcon(entry->id, &icon) || !icon.bmp) return;
        const Int32 size = Min(18, Min(info->width, info->height) - 2); if (size <= 0) return;
        area->DrawSetPen(background);
        area->DrawBitmap(icon.bmp, info->xpos + (info->width - size) / 2, info->ypos + (info->height - size) / 2,
            size, size, icon.x, icon.y, icon.w, icon.h, BMP_ALLOWALPHA | BMP_NORMALSCALED);
        return;
    }
    String text = SearchCellText(*entry, column, dialog->_language);
    if (!text.IsPopulated()) return;
    // Keep all text within its own column even for very long descriptions.
    Int32 firstBreak = 0;
    if (text.FindFirst("\n"_s, &firstBreak)) text = text.SubStr(0, firstBreak);
    const Int32 available = Max(0, info->width - 8);
    if (area->DrawGetTextWidth(text) > available)
    {
        Int32 low = 0, high = text.GetLength();
        while (low < high)
        {
            const Int32 middle = (low + high + 1) / 2;
            if (area->DrawGetTextWidth(text.SubStr(0, middle) + String("…")) <= available) low = middle; else high = middle - 1;
        }
        text = low > 0 ? text.SubStr(0, low) + String("…") : String();
    }
    area->DrawSetTextCol(IsSelected(root, nullptr, item) ? COLOR_TEXT_SELECTED : COLOR_TEXT, background);
    area->DrawText(text, info->xpos + 4, info->ypos + (info->height - area->DrawGetFontHeight()) / 2);
}
inline String CommandSearchTree::GetBubbleHelp(void* root, void*, void* item, Int32 column, MouseInfo*)
{
    if (!root) return String();
    auto* dialog = static_cast<CommandSearchDialog*>(root); const SearchCommand* entry = dialog->Entry(item);
    return entry ? SearchCellText(*entry, column == kSearchIcon ? kSearchName : column, dialog->_language) : String();
}
inline Int32 CommandSearchTree::DoubleClick(void* root, void*, void* item, Int32, MouseInfo*)
{
    if (!root || !item) return true;
    auto* dialog = static_cast<CommandSearchDialog*>(root); dialog->Select(static_cast<CommandSearchRow*>(item)->position); dialog->Accept(); return true;
}
inline Bool CommandSearchTree::HeaderClick(void* root, void*, Int32 column, Int32, Bool, Int32, Int32, GeUserArea*)
{
    if (!root || column < kSearchName || column > kSearchId) return false;
    static_cast<CommandSearchDialog*>(root)->ToggleHeaderSort(column);
    return true;
}
}
#endif
