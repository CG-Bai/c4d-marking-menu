#ifndef MARKING_EDITOR_DATAFLOW_H
#define MARKING_EDITOR_DATAFLOW_H
#include "settings_model.h"
namespace marking
{
inline Bool SameChildren(const Slot& first,const Slot& second)
{
    if (first.columns!=second.columns || first.children.size()!=second.children.size()) return false;
    for (size_t i=0;i<first.children.size();++i) if (EncodeSlot(first.children[i])!=EncodeSlot(second.children[i])) return false;
    return true;
}
inline Bool SameLibrary(const std::vector<Slot>& first,const std::vector<Slot>& second)
{
    if (first.size()!=second.size()) return false;
    for (size_t i=0;i<first.size();++i) if (EncodeSlot(first[i])!=EncodeSlot(second[i])) return false;
    return true;
}
inline Bool EditorConflict(Int32 language)
{
    MessageDialog(Text("此按钮或预设已在其他窗口修改或删除。当前窗口的草稿仍保留；请取消后重新打开，避免覆盖其他修改。",
        "This button or preset was changed or removed in another window. This draft is retained. Cancel and reopen it to avoid overwriting those edits.",language));
    return false;
}
inline Bool CanUpdateLibrary(const std::vector<Slot>& before,const std::vector<Slot>& after,const std::vector<Slot>& current)
{ return SameLibrary(before,after) || SameLibrary(before,current) || SameLibrary(after,current); }
inline void UpdateLibrary(const std::vector<Slot>& before,const std::vector<Slot>& after,std::vector<Slot>& current)
{ if (!SameLibrary(before,after)) current=after; }
}
#endif
