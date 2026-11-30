#ifndef MARKING_COMMAND_SEARCH_H
#define MARKING_COMMAND_SEARCH_H
#include "settings_model.h"
#include "async_dialog.h"
#include "customgui_listview.h"
#include "lib_iconcollection.h"
#include "operatingsystem.h"
#include <unordered_set>
#ifdef DrawText
#undef DrawText
#endif

namespace marking
{
constexpr Int32 kSearchCommands=-10000;
enum SearchColumn { kSearchIcon=1,kSearchName,kSearchInformation,kSearchPlugin,kSearchType,kSearchId };
inline Int32 SearchColumnWidth(Int32 column)
{
    const Int32 widths[]={30,230,330,150,110,100};
    return column>=kSearchIcon && column<=kSearchId ? widths[column-1] : 100;
}
inline String CommandTypeName(PLUGINTYPE type,Int32 language)
{
    switch (type)
    {
        case PLUGINTYPE::TOOL: return Text("工具","Tool",language);
        case PLUGINTYPE::OBJECT: return Text("对象","Object",language);
        case PLUGINTYPE::TAG: return Text("标签","Tag",language);
        case PLUGINTYPE::MATERIAL: return Text("材质","Material",language);
        case PLUGINTYPE::SHADER: return Text("着色器","Shader",language);
        case PLUGINTYPE::VIDEOPOST: return Text("渲染效果","Render Effect",language);
        default: return Text("命令","Command",language);
    }
}
inline String CommandPluginName(BasePlugin* plugin)
{
    if (!plugin) return String();
    Filename file=plugin->GetFilename(); if (!file.GetString().IsPopulated()) return String();
    file.SetSuffix(String());
    return file.GetFileString();
}
inline Bool IsToolHistoryCommand(Int32 id)
{ return id>=ID_LASTTOOL_START && id<=ID_LASTTOOL_END; }
inline BasePlugin* SearchCommandPlugin(Int32 id)
{
    // A tool can also have a command/node registration with the same ID.
    // ANY can return that wrapper; prefer the actual tool for its metadata.
    if (BasePlugin* tool=FindPlugin(id,PLUGINTYPE::TOOL)) return tool;
    return FindPlugin(id,PLUGINTYPE::ANY);
}
struct SearchCommand
{
    Int32 id=0;
    String name,zh,en,information,plugin,search;
    PLUGINTYPE type=PLUGINTYPE::COMMAND;
};
inline String SearchCellText(const SearchCommand& command,Int32 column,Int32 language)
{
    switch (column)
    {
        case kSearchName: return Chinese(language) ? command.zh : command.en;
        case kSearchInformation: return command.information;
        case kSearchPlugin: return command.plugin;
        case kSearchType: return CommandTypeName(command.type,language);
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
        if (id<=0 || id==100004788 || IsToolHistoryCommand(id) || !_seen.insert(id).second) return;
        const String raw=GetCommandName(id);
        if (!raw.IsPopulated()) return;
        const String name=CleanCommandName(raw);
        if (!name.IsPopulated()) return;
        SearchCommand command; command.id=id; command.name=name;
        command.zh=ActionName(id,1); command.en=ActionName(id,2);
        command.information=GetCommandHelp(id);
        if (BasePlugin* plugin=SearchCommandPlugin(id))
        { command.type=plugin->GetPluginType(); command.plugin=CommandPluginName(plugin); }
        command.search=(name+String(" ")+command.zh+String(" ")+command.en+String(" ")+
            command.information+String(" ")+command.plugin+String(" ")+CommandTypeName(command.type,1)+String(" ")+
            CommandTypeName(command.type,2)+String(" ")+String::IntToString(id)).ToLower();
        commands.push_back(command);
    }
    void Collect(const BaseContainer& source,Int32 depth=0)
    {
        if (depth>32) return;
        BaseContainer copy=source; BrowseContainer browse(&copy); Int32 id=0; GeData* data=nullptr;
        while (browse.GetNext(&id,&data))
        {
            if (!data) continue;
            Add(id);
            if (data->GetType()==DA_CONTAINER) Collect(*data->GetContainer(),depth+1);
            else if (data->GetType()==DA_LONG) Add(data->GetInt32());
            else if (data->GetType()==DA_STRING) Add(NativeCommandId(data->GetString()));
        }
    }
public:
    std::vector<SearchCommand> commands;
    void Build()
    {
        commands.clear(); _seen.clear();
        // Use the host command/layout inventory, including commands outside
        // our preset categories. Resolve names but never execute commands.
        BaseContainer inventory;
        HostCommandInventory(inventory);
        Collect(inventory);
        AutoAlloc<AtomArray> plugins;
        if (plugins && FilterPluginList(*plugins,PLUGINTYPE::ANY,true))
            for (Int32 i=0;i<plugins->GetCount();++i)
                if (BasePlugin* plugin=static_cast<BasePlugin*>(plugins->GetIndex(i))) Add(plugin->GetID());
        for (const auto& item:kNativeCommandAliases) Add(item.id);
        for (const auto& item:kPresets) Add(item.action);
        std::sort(commands.begin(),commands.end(),[](const SearchCommand& a,const SearchCommand& b)
        { const Int compared=a.name.LexCompare(b.name); return compared==0 ? a.id<b.id : compared<0; });
    }
    std::vector<Int32> Filter(const String& query) const
    {
        std::vector<String> words; String word;
        for (Int32 i=0;i<query.GetLength();++i)
        {
            const String character=query.SubStr(i,1);
            if (character==" "_s || character=="\t"_s)
            { if (word.IsPopulated()) words.push_back(word.ToLower()); word=String(); }
            else word+=character;
        }
        if (word.IsPopulated()) words.push_back(word.ToLower());
        std::vector<Int32> matches;
        for (Int32 i=0;i<static_cast<Int32>(commands.size());++i)
        {
            Bool match=true; Int32 position=0;
            for (const String& token:words) if (!commands[i].search.FindFirst(token,&position)) { match=false; break; }
            if (match) matches.push_back(i);
        }
        return matches;
    }
};

struct CommandSearchRow { Int32 position=0,commandIndex=0; };
class CommandSearchDialog;
class CommandSearchTree : public TreeViewFunctions
{
public:
    void* GetFirst(void* root,void*) override;
    void* GetDown(void*,void*,void*) override { return nullptr; }
    void* GetNext(void* root,void*,void* item) override;
    void* GetPred(void* root,void*,void* item) override;
    Bool IsSelected(void* root,void*,void* item) override;
    Bool IsOpened(void*,void*,void*) override { return false; }
    void Select(void* root,void*,void* item,Int32 mode) override;
    String GetName(void* root,void*,void* item) override;
    Int GetId(void* root,void*,void* item) override;
    Int32 GetColumnWidth(void*,void*,void*,Int32 column,GeUserArea*) override { return SearchColumnWidth(column); }
    Int32 GetHeaderColumnWidth(void*,void*,Int32 column,GeUserArea*) override { return SearchColumnWidth(column); }
    Int32 GetLineHeight(void*,void*,void*,Int32,GeUserArea* area) override { return area ? Max(22,area->DrawGetFontHeight()+6) : 22; }
    void DrawCell(void* root,void*,void* item,Int32 column,DrawInfo* info,const GeData& background) override;
    String GetBubbleHelp(void* root,void*,void* item,Int32 column,MouseInfo*) override;
    Int32 DoubleClick(void* root,void*,void* item,Int32,MouseInfo*) override;
    Int32 GetDragType(void*,void*,void*) override { return NOTOK; }
};
class CommandSearchDialog : public AsyncDialog
{
    friend class CommandSearchTree;
    enum { SEARCH=20,RESULTS=21,COUNT=22,DETAIL=23,REFRESH=24 };
    CommandCatalog _catalog;
    TreeViewCustomGui* _tree=nullptr;
    CommandSearchTree _functions;
    std::vector<CommandSearchRow> _rows;
    Int32 _language=0,_selected=-1,_command=0;
    String T(const Char* zh,const Char* en) const { return Text(zh,en,_language); }
    const SearchCommand* Entry(void* item) const
    {
        if (!item) return nullptr;
        const Int32 index=static_cast<CommandSearchRow*>(item)->commandIndex;
        return index>=0 && index<static_cast<Int32>(_catalog.commands.size()) ? &_catalog.commands[index] : nullptr;
    }
    void Detach()
    {
        if (!_tree) return;
        // The GUI must release cached row/focus pointers before a filter or
        // refresh reallocates the vectors backing the native tree callbacks.
        _tree->SetFocusItem(nullptr); _tree->SetRoot(nullptr,&_functions,nullptr);
    }
    void PrepareClose() override { Detach(); _tree=nullptr; }
    void Fill()
    {
        Detach();
        String query; GetString(SEARCH,query); const auto matches=_catalog.Filter(query);
        _rows.clear(); _rows.reserve(matches.size()); _selected=-1;
        for (Int32 index:matches) _rows.push_back({static_cast<Int32>(_rows.size()),index});
        if (_tree)
        {
            _tree->SetRoot(this,&_functions,this); _tree->Refresh();
            if (!_rows.empty()) _tree->MakeVisible(&_rows.front());
        }
        SetString(COUNT,String::IntToString(static_cast<Int32>(_rows.size()))+T(" 个结果 / "," matches / ")+
            String::IntToString(static_cast<Int32>(_catalog.commands.size()))+T(" 个命令"," commands"));
        SetString(DETAIL,T("选择一项后点“使用此功能”，或双击结果。","Select a result and use it, or double-click the result."));
        Enable(IDC_OK,false);
    }
    void Select(Int32 position)
    {
        _selected=position;
        if (_selected<0 || _selected>=static_cast<Int32>(_rows.size())) { _selected=-1; Enable(IDC_OK,false); return; }
        const auto& command=_catalog.commands[_rows[_selected].commandIndex];
        SetString(DETAIL,command.name+String(" · ")+CommandTypeName(command.type,_language)+String(" · ")+String::IntToString(command.id));
        Enable(IDC_OK,true);
    }
    void Accept()
    {
        if (_selected<0 || _selected>=static_cast<Int32>(_rows.size())) return;
        _command=_catalog.commands[_rows[_selected].commandIndex].id;
        Finish(true);
    }
public:
    explicit CommandSearchDialog(Int32 language) : _language(language) { DialogLanguage(language); }
    void DestroyWindow() override { _tree=nullptr; }
    Int32 Value() const { return _command; }
    Bool CreateLayout() override
    {
        SetTitle(T("搜索全部命令","Search All Commands"));
        GroupBorderSpace(12,12,12,12); GroupSpace(6,8);
        GroupBegin(10,BFH_SCALEFIT | BFV_TOP,3,1,String(),0);
        AddStaticText(0,BFH_LEFT,0,0,T("搜索","Search"),0);
        AddEditText(SEARCH,BFH_SCALEFIT,400); AddButton(REFRESH,BFH_LEFT,90,0,T("刷新","Refresh")); GroupEnd();
        AddStaticText(COUNT,BFH_SCALEFIT,0,0,String(),0);
        BaseContainer properties;
        properties.SetBool(TREEVIEW_BORDER,true); properties.SetBool(TREEVIEW_HIDE_LINES,true);
        properties.SetBool(TREEVIEW_NO_MULTISELECT,true); properties.SetBool(TREEVIEW_HAS_HEADER,true);
        properties.SetBool(TREEVIEW_RESIZE_HEADER,true); properties.SetBool(TREEVIEW_FIXED_LAYOUT,true);
        properties.SetBool(TREEVIEW_NOAUTOCOLUMNS,true); properties.SetBool(TREEVIEW_ALTERNATE_BG,true);
        properties.SetBool(TREEVIEW_CURSORKEYS,true); properties.SetBool(TREEVIEW_NOENTERRENAME,true);
        properties.SetBool(TREEVIEW_NO_DELETE,true);
        _tree=static_cast<TreeViewCustomGui*>(AddCustomGui(RESULTS,CUSTOMGUI_TREEVIEW,String(),
            BFH_SCALEFIT | BFV_SCALEFIT,SizePix(280),SizePix(160),properties));
        if (!_tree) return false;
        BaseContainer columns;
        for (Int32 column=kSearchIcon;column<=kSearchId;++column) columns.SetInt32(column,column==kSearchName ? LV_USERTREE : LV_USER);
        _tree->SetLayout(6,columns);
        const String titles[]={T("图标","Icon"),T("名称","Name"),T("信息","Information"),T("插件","Plugin"),T("类型","Type"),"ID"_s};
        for (Int32 column=kSearchIcon;column<=kSearchId;++column)
        { _tree->SetHeaderText(column,titles[column-1]); _tree->SetColumnWidthUser(column,SearchColumnWidth(column)); }
        AddStaticText(DETAIL,BFH_SCALEFIT,0,0,String(),0);
        GroupBegin(12,BFH_RIGHT | BFV_TOP,2,1,String(),0);
        AddButton(IDC_OK,BFH_LEFT,140,0,T("使用此功能","Use This Function"));
        AddButton(IDC_CANCEL,BFH_LEFT,100,0,T("取消","Cancel")); GroupEnd(); return true;
    }
    Bool InitValues() override { _catalog.Build(); Fill(); Activate(SEARCH); return true; }
    Bool Command(Int32 id,const BaseContainer&) override
    {
        if (id==IDC_CANCEL) { Detach(); _tree=nullptr; Finish(false); }
        else if (id==IDC_OK) Accept();
        else if (id==SEARCH) Fill();
        else if (id==REFRESH) { Detach(); _catalog.Build(); Fill(); }
        return true;
    }
};
inline void* CommandSearchTree::GetFirst(void* root,void*)
{
    if (!root) return nullptr;
    auto& rows=static_cast<CommandSearchDialog*>(root)->_rows;
    return rows.empty() ? nullptr : &rows.front();
}
inline void* CommandSearchTree::GetNext(void* root,void*,void* item)
{
    if (!root || !item) return nullptr;
    auto& rows=static_cast<CommandSearchDialog*>(root)->_rows; const Int32 next=static_cast<CommandSearchRow*>(item)->position+1;
    return next>=0 && next<static_cast<Int32>(rows.size()) ? &rows[next] : nullptr;
}
inline void* CommandSearchTree::GetPred(void* root,void*,void* item)
{
    if (!root || !item) return nullptr;
    auto& rows=static_cast<CommandSearchDialog*>(root)->_rows; const Int32 previous=static_cast<CommandSearchRow*>(item)->position-1;
    return previous>=0 && previous<static_cast<Int32>(rows.size()) ? &rows[previous] : nullptr;
}
inline Bool CommandSearchTree::IsSelected(void* root,void*,void* item)
{ return root && item && static_cast<CommandSearchDialog*>(root)->_selected==static_cast<CommandSearchRow*>(item)->position; }
inline void CommandSearchTree::Select(void* root,void*,void* item,Int32 mode)
{
    if (!root) return;
    auto* dialog=static_cast<CommandSearchDialog*>(root);
    dialog->Select(item && mode!=SELECTION_SUB ? static_cast<CommandSearchRow*>(item)->position : -1);
    if (dialog->_tree) dialog->_tree->Refresh();
}
inline String CommandSearchTree::GetName(void* root,void*,void* item)
{
    if (!root) return String();
    auto* dialog=static_cast<CommandSearchDialog*>(root); const SearchCommand* entry=dialog->Entry(item);
    return entry ? SearchCellText(*entry,kSearchName,dialog->_language) : String();
}
inline Int CommandSearchTree::GetId(void* root,void*,void* item)
{
    if (!root) return 0;
    const SearchCommand* entry=static_cast<CommandSearchDialog*>(root)->Entry(item); return entry ? entry->id : 0;
}
inline void CommandSearchTree::DrawCell(void* root,void*,void* item,Int32 column,DrawInfo* info,const GeData& background)
{
    if (!root || !info || !info->frame || info->width<=0 || info->height<=0) return;
    auto* dialog=static_cast<CommandSearchDialog*>(root); const SearchCommand* entry=dialog->Entry(item);
    if (!entry) return;
    GeUserArea* area=info->frame;
    if (column==kSearchIcon)
    {
        IconData icon;
        if (!GetIcon(entry->id,&icon) || !icon.bmp) return;
        const Int32 size=Min(18,Min(info->width,info->height)-2); if (size<=0) return;
        area->DrawSetPen(background);
        area->DrawBitmap(icon.bmp,info->xpos+(info->width-size)/2,info->ypos+(info->height-size)/2,
            size,size,icon.x,icon.y,icon.w,icon.h,BMP_ALLOWALPHA | BMP_NORMALSCALED);
        return;
    }
    String text=SearchCellText(*entry,column,dialog->_language);
    if (!text.IsPopulated()) return;
    // Keep all text within its own column even for very long descriptions.
    Int32 firstBreak=0;
    if (text.FindFirst("\n"_s,&firstBreak)) text=text.SubStr(0,firstBreak);
    const Int32 available=Max(0,info->width-8);
    if (area->DrawGetTextWidth(text)>available)
    {
        Int32 low=0,high=text.GetLength();
        while (low<high)
        {
            const Int32 middle=(low+high+1)/2;
            if (area->DrawGetTextWidth(text.SubStr(0,middle)+String("…"))<=available) low=middle; else high=middle-1;
        }
        text=low>0 ? text.SubStr(0,low)+String("…") : String();
    }
    area->DrawSetTextCol(IsSelected(root,nullptr,item) ? COLOR_TEXT_SELECTED : COLOR_TEXT,background);
    area->DrawText(text,info->xpos+4,info->ypos+(info->height-area->DrawGetFontHeight())/2);
}
inline String CommandSearchTree::GetBubbleHelp(void* root,void*,void* item,Int32 column,MouseInfo*)
{
    if (!root) return String();
    auto* dialog=static_cast<CommandSearchDialog*>(root); const SearchCommand* entry=dialog->Entry(item);
    return entry ? SearchCellText(*entry,column==kSearchIcon ? kSearchName : column,dialog->_language) : String();
}
inline Int32 CommandSearchTree::DoubleClick(void* root,void*,void* item,Int32,MouseInfo*)
{
    if (!root || !item) return true;
    auto* dialog=static_cast<CommandSearchDialog*>(root); dialog->Select(static_cast<CommandSearchRow*>(item)->position); dialog->Accept(); return true;
}
}
#endif
