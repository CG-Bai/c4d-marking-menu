#ifndef MARKING_ASYNC_DIALOG_H
#define MARKING_ASYNC_DIALOG_H
#include "c4d.h"
#include "sdk_compat.h"
#include "settings_model.h"
#include <functional>
#include <memory>
#include <vector>
#include <algorithm>

namespace marking
{
using namespace cinema;
// The owner outlives every callback. Closed windows are collected on the next
// open, never while one of their own event handlers is still on the stack.
class AsyncDialog : public GeDialog
{
    std::vector<std::unique_ptr<AsyncDialog>> _children;
    std::function<Bool(AsyncDialog&)> _accept;
    Bool _draftEditor = true;
    Bool _finishing = false;
    Int32 _dialogLanguage = 0;
protected:
    virtual void PrepareClose() {}
    Bool IsFinishing() const { return _finishing; }
    void DialogLanguage(Int32 language) { _dialogLanguage = language; }
    void ReadOnlyWindow() { _draftEditor = false; }
    Bool ChildrenFinished()
    {
        if (!HasChildren(true)) return true;
        MessageDialog(Text("请先在打开的子窗口中点击确定或取消，再关闭或替换当前草稿。",
            "Finish or cancel the open child windows before closing or replacing this draft.", _dialogLanguage));
        return false;
    }
    Bool Finish(Bool accepted)
    {
        if (!ChildrenFinished()) return false;
        if (accepted && _accept && !_accept(*this)) return false;
        ShutdownChildren();
        PrepareClose();
        _finishing = true;
        const Bool closed = Close();
        _finishing = false;
        return closed;
    }
public:
    ~AsyncDialog() override { ShutdownChildren(); }
    Bool HasChildren(Bool editorsOnly = false)
    {
        for (const auto& child : _children) if (child->IsOpen() && (!editorsOnly || child->_draftEditor)) return true;
        return false;
    }
    void ShutdownChildren()
    {
        for (const auto& child : _children)
        {
            child->ShutdownChildren();
            child->_accept = nullptr;
            if (child->IsOpen())
            {
                child->PrepareClose();
                child->_finishing = true;
                child->Close();
                child->_finishing = false;
            }
        }
        _children.clear();
    }
    template<class Dialog, class Accept> Bool OpenChild(std::unique_ptr<Dialog> child, Int32 width, Int32 height, Accept accept)
    {
        _children.erase(std::remove_if(_children.begin(), _children.end(),
            [](const std::unique_ptr<AsyncDialog>& closed) { return !closed->IsOpen(); }), _children.end());
        child->_accept = [accept](AsyncDialog& dialog) { return accept(static_cast<Dialog&>(dialog)); };
        Dialog* opened = child.get(); _children.push_back(std::move(child));
        // Use a normal asynchronous window. The popup variant has no native
        // title bar/close button in C4D 2026 and cannot be dragged normally.
        if (opened->Open(DLG_TYPE::ASYNC, 0, -1, -1, width, height)) return true;
        MessageDialog(Text("无法打开编辑窗口，请关闭不用的插件窗口后重试。",
            "Could not open the editor. Close unused plugin windows and try again.", _dialogLanguage));
        return false;
    }
    template<class Dialog> Bool OpenChild(std::unique_ptr<Dialog> child, Int32 width, Int32 height)
    {
        return OpenChild(std::move(child), width, height, [](Dialog&) { return true; });
    }
    Bool AskClose() override
    {
        if (_finishing) return false;
        if (!ChildrenFinished()) return true;
        ShutdownChildren();
        PrepareClose();
        return false;
    }
};
}
#endif
