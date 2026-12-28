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
#if defined(_WIN32) && defined(C4D_H__)
inline std::vector<void*>& OwnPluginDialogHandles()
{
    static std::vector<void*> handles;
    return handles;
}
inline void RegisterOwnDialogHandle(void* handle)
{
    if (!handle) return;
    auto& list = OwnPluginDialogHandles();
    if (std::find(list.begin(), list.end(), handle) == list.end()) list.push_back(handle);
}
inline void UnregisterOwnDialogHandle(void* handle)
{
    if (!handle) return;
    auto& list = OwnPluginDialogHandles();
    list.erase(std::remove(list.begin(), list.end(), handle), list.end());
}
#endif
// The owner outlives every callback. Closed windows are collected on the next
// open, never while one of their own event handlers is still on the stack.
class AsyncDialog : public GeDialog
{
    std::vector<std::unique_ptr<AsyncDialog>> _children;
    std::function<Bool(AsyncDialog&)> _accept;
    Bool _draftEditor = true;
    Bool _finishing = false;
    Int32 _dialogLanguage = 0;
#if defined(_WIN32) && defined(C4D_H__)
    void* _registeredWindowHandle = nullptr;
#endif
protected:
    virtual void PrepareClose() {}
    void TrackOwnWindowHandle()
    {
#if defined(_WIN32) && defined(C4D_H__)
        if (void* h = GetWindowHandle())
        {
            if (_registeredWindowHandle && _registeredWindowHandle != h)
                UnregisterOwnDialogHandle(_registeredWindowHandle);
            _registeredWindowHandle = h;
            RegisterOwnDialogHandle(h);
        }
#endif
    }
    void UntrackOwnWindowHandle()
    {
#if defined(_WIN32) && defined(C4D_H__)
        if (_registeredWindowHandle)
        {
            UnregisterOwnDialogHandle(_registeredWindowHandle);
            _registeredWindowHandle = nullptr;
        }
#endif
    }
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
        UntrackOwnWindowHandle();
        _finishing = true;
        const Bool closed = Close();
        _finishing = false;
        return closed;
    }
public:
    ~AsyncDialog() override { UntrackOwnWindowHandle(); ShutdownChildren(); }
#if defined(_WIN32) && defined(C4D_H__)
    Int32 Message(const BaseContainer& msg, BaseContainer& result) override
    {
        TrackOwnWindowHandle();
        return GeDialog::Message(msg, result);
    }
#endif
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
        if (opened->Open(DLG_TYPE::ASYNC, 0, -1, -1, width, height))
        {
            opened->TrackOwnWindowHandle();
            return true;
        }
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
        UntrackOwnWindowHandle();
        return false;
    }
};
}
#endif
