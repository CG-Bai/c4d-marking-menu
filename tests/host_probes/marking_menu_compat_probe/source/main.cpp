// One-shot, silent, read-only checks for an authorized Cinema 4D 2026 host.
// Kept outside plugins/ so normal ALL_BUILD never compiles or installs test modules.
#include "c4d.h"
#include "c4d_messagedata.h"
#include "../../../plugins/c4d_marking_menu/source/configuration_file.h"
#include "../../../plugins/c4d_marking_menu/source/menu_edit_buffer.h"
#include "../../../plugins/c4d_marking_menu/source/name_fields.h"
#include "../../../plugins/c4d_marking_menu/source/command_search.h"
#include "../../../plugins/c4d_marking_menu/source/editor_dataflow.h"
#include <cstdlib>
#include <fstream>
#include <string>

using namespace cinema;
namespace
{
std::string ProbeOutputDir()
{
    if (const char* env = std::getenv("MARKING_PROBE_OUTPUT_DIR"))
        if (*env) return std::string(env);
    return ".";
}

void RunTests()
{
    using namespace marking;
    const std::string outDir = ProbeOutputDir();
    const std::string path = outDir + "/runtime-v" + kPluginVersion + "-2026.txt";
    int failures = 0; std::string report;
    const auto check = [&](Bool okay, const char* message)
    {
        report += okay ? "PASS: " : "FAIL: "; report += message; report += "\n";
        if (!okay) ++failures;
        std::ofstream(path, std::ios::binary) << report;
    };
    BaseContainer before; const BaseContainer* world = GetWorldPluginData(kSettingsId); if (world) before = *world;
    check(API_VERSION >= 2026000 && API_VERSION < 2027000, "checks compiled for Cinema 4D 2026");
    Settings defaults; Defaults(defaults);
    BaseContainer encoded; Encode(defaults, encoded);
    check(kSchema == 12 && EncodedConfigurationValid(encoded), "dynamic shortcut sets and preset libraries encode as valid schema 12");
    Settings decoded; Decode(encoded, decoded); BaseContainer roundtrip; Encode(decoded, roundtrip);
    check(roundtrip == encoded, "all four banks and stable IDs survive normalization unchanged");
    const Filename file(String((outDir + "/validation-v" + kPluginVersion + ".c4dmenu").c_str()));
    Settings portable; const Bool io = ExportConfiguration(file, defaults) && ImportConfiguration(file, portable);
    BaseContainer portableData; Encode(portable, portableData);
    check(io && portableData == encoded, "actual HyperFile export/import preserves every mode, name, style, submenu and ID");
    CommandCatalog catalog; catalog.Build();
    check(catalog.commands.size() > 1000, "native command inventory loads safely with information, plugin and type metadata");
    const auto matches = catalog.Filter("Optimize"_s, 2);
    check(!matches.empty() && catalog.commands[matches.front()].id == 14039, "relevance ranking places exact Optimize match first");
    const BaseContainer* worldAfter = GetWorldPluginData(kSettingsId);
    check(world ? worldAfter && *worldAfter == before : !worldAfter, "all integration checks leave user preferences unchanged");
    report += failures ? "RESULT: FAILED\n" : "RESULT: PASSED\n";
    std::ofstream(path, std::ios::binary) << report;
}

class SilentChecks : public MessageData
{
    Bool _done = false;
public:
    Int32 GetTimer() override { return _done ? 0 : 1500; }
    Bool CoreMessage(Int32 id, const BaseContainer&) override
    {
        if (id == MSG_TIMER && !_done) { _done = true; RunTests(); }
        return true;
    }
};
}
Bool MARKING_CINEMA_SCOPE PluginStart()
{
    return RegisterMessagePlugin(1000004, "Marking Menu One-shot Silent Checks"_s, 0, NewObjClear(SilentChecks));
}
void MARKING_CINEMA_SCOPE PluginEnd() {}
Bool MARKING_CINEMA_SCOPE PluginMessage(Int32 id, void*) { return id == C4DPL_INIT_SYS ? g_resource.Init() : false; }
