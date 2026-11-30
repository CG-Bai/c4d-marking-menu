#ifndef MARKING_NAME_FIELDS_H
#define MARKING_NAME_FIELDS_H
#include "settings_model.h"

namespace marking
{
// Generated fallback text is presentation, not a stored custom name. Compare
// against what was actually filled into each field before reading it back.
struct SlotNameFields
{
    String zh,en;
    void Fill(const Slot& slot)
    {
        zh=slot.autoName ? ActionName(slot.action,1) : SlotName(slot,1);
        en=slot.autoName ? ActionName(slot.action,2) : SlotName(slot,2);
    }
    Bool Read(Slot& slot,const String& visibleZh,const String& visibleEn)
    {
        const Bool changedZh=zh!=visibleZh,changedEn=en!=visibleEn;
        if (!changedZh && !changedEn) return false;
        if (changedZh) slot.label=visibleZh;
        if (changedEn) slot.labelEn=visibleEn;
        slot.autoName=false; zh=visibleZh; en=visibleEn;
        return true;
    }
};
}
#endif
