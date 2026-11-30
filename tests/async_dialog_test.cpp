#define MARKING_SDK_COMPAT_H
#define MARKING_SETTINGS_MODEL_H
#include "../plugins/c4d_marking_menu/source/async_dialog.h"
#include <cstdio>

namespace
{
int alive=0,destroyedInHandler=0;
struct Window : marking::AsyncDialog
{
    int draft=0;
    bool inHandler=false;
    bool vetoManualClose=false;
    Window() { ++alive; }
    ~Window() override { if (inHandler) ++destroyedInHandler; --alive; }
    bool Accept() { inHandler=true; const bool result=Finish(true); inHandler=false; return result; }
    bool Cancel() { inHandler=true; const bool result=Finish(false); inHandler=false; return result; }
    void Preview() { ReadOnlyWindow(); }
    cinema::Bool AskClose() override
    {
        if (IsFinishing()) return false;
        if (vetoManualClose) return true;
        return marking::AsyncDialog::AskClose();
    }
};
}
int main()
{
    using namespace cinema;
    int failures=0,confirmed=0;
    const auto check=[&](bool okay,const char* message){ if (!okay) { std::printf("FAIL: %s\n",message); ++failures; } };
    {
        Window owner;
        auto child=std::make_unique<Window>(); Window* pending=child.get();
        check(owner.OpenChild(std::move(child),560,560,[&](Window& accepted){ confirmed=accepted.draft; return true; }),"owned child opens without blocking its caller");
        check(lastOpenedType==DLG_TYPE::ASYNC,"editor requests a standard asynchronous window with native title bar and close button");
        pending->draft=42;
        check(confirmed==0 && owner.HasChildren(true),"pending edits stay local until confirmation");
        check(pending->Cancel() && confirmed==0,"cancel closes without applying the draft");
        check(alive==2,"closed window object survives until its own event handler returns");
        auto next=std::make_unique<Window>(); pending=next.get();
        owner.OpenChild(std::move(next),560,560,[&](Window& accepted){ confirmed=accepted.draft; return true; });
        check(alive==2,"next open collects the previous closed window");
        pending->draft=73;
        check(pending->Accept() && confirmed==73 && !owner.HasChildren(),"confirmation applies once and closes the child");
        auto rejected=std::make_unique<Window>(); Window* conflict=rejected.get();
        owner.OpenChild(std::move(rejected),560,560,[](Window&){ return false; });
        conflict->draft=89;
        check(!conflict->Accept() && conflict->IsOpen() && conflict->draft==89,"rejected confirmation keeps its window and draft available");
        const int previousNotices=notices;
        check(owner.AskClose() && notices==previousNotices+1,"closing the owner waits for unfinished edit windows");
        conflict->Cancel();
        auto parent=std::make_unique<Window>(); Window* parentEditor=parent.get();
        owner.OpenChild(std::move(parent),900,460,[&](Window&){ ++confirmed; return true; });
        auto grandchild=std::make_unique<Window>(); Window* nested=grandchild.get();
        parentEditor->OpenChild(std::move(grandchild),1150,720);
        const int beforeNested=confirmed;
        check(!parentEditor->Accept() && parentEditor->IsOpen() && confirmed==beforeNested,"parent confirmation waits for nested editors without applying partial data");
        nested->Cancel();
        auto preview=std::make_unique<Window>(); Window* readOnly=preview.get(); readOnly->Preview();
        parentEditor->OpenChild(std::move(preview),650,620);
        check(!parentEditor->HasChildren(true) && parentEditor->HasChildren(),"read-only previews do not count as unfinished edits");
        check(parentEditor->Accept() && confirmed==beforeNested+1,"confirmation automatically closes read-only previews");
        auto closing=std::make_unique<Window>();
        owner.OpenChild(std::move(closing),560,560,[&](Window&){ confirmed=999; return true; });
        owner.ShutdownChildren();
        check(alive==1 && confirmed!=999,"owner shutdown closes and destroys children without invoking confirmation callbacks");
        failNextOpen=true;
        check(!owner.OpenChild(std::make_unique<Window>(),560,560),"native open failure is reported without applying an editor");
        auto guarded=std::make_unique<Window>(); Window* guardPtr=guarded.get(); guardPtr->vetoManualClose=true;
        owner.OpenChild(std::move(guarded),560,560);
        check(!guardPtr->Close() && guardPtr->IsOpen(),"title-bar close triggers AskClose unsaved guard");
        check(guardPtr->Cancel() && !guardPtr->IsOpen(),"explicit OK/Cancel bypasses manual AskClose guard via IsFinishing");
    }
    check(alive==0 && destroyedInHandler==0,"all owned dialogs are reclaimed without deleting an active event handler");
    std::printf("Asynchronous dialog ownership, confirm/cancel, nesting and shutdown: %s\n",failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
