// Roblox's settings file: one element read and changed, the rest untouched.

#include "roblox_settings.h"
#include "check.h"

#include <cstdio>

namespace rs = stud::ui::roblox_settings;

int main() {
    const QString xml = QStringLiteral(
        "<Properties>\n"
        "\t<bool name=\"CameraYInverted\">false</bool>\n"
        "\t<float name=\"MasterVolume\">0.5</float>\n"
        "\t<float name=\"MasterVolumeStudio\">1</float>\n"
        "</Properties>\n");

    const auto volume = rs::read(xml, QStringLiteral("MasterVolume"));
    expect(volume && volume->first == "float" && volume->second == "0.5", "reads type and value");
    expect(!rs::read(xml, QStringLiteral("Missing")), "an absent element reads as nothing");

    const QString changed = rs::write(xml, QStringLiteral("MasterVolume"), QStringLiteral("0.8"));
    expect(rs::read(changed, QStringLiteral("MasterVolume"))->second == "0.8", "writes the value");
    expect(rs::read(changed, QStringLiteral("MasterVolumeStudio"))->second == "1",
           "a name that starts the same is left alone");
    expect(QString(changed).replace(QStringLiteral("0.8"), QStringLiteral("0.5")) == xml,
           "nothing else changes");
    expect(rs::write(xml, QStringLiteral("Missing"), QStringLiteral("1")) == xml,
           "an absent element is not added");

    // Saving Stud's settings replaces a cap Stud wrote, never one chosen in Roblox's menu.
    const auto capped = [](const char* cap, int value) {
        const QString file = QStringLiteral("<int name=\"FramerateCap\">%1</int>").arg(QLatin1String(cap));
        return rs::read(rs::with_frame_cap(file, value, {144, 171}), QStringLiteral("FramerateCap"))->second;
    };
    expect(capped("180", rs::kUncapped) == "180", "a chosen cap survives turning frame generation on");
    expect(capped("180", 171) == "180", "a chosen cap survives going back to VSync");
    expect(capped("-1", rs::kUncapped) == "9999", "Roblox's default is lifted");
    expect(capped("171", rs::kUncapped) == "9999", "a screen's rate is lifted");
    expect(capped("9999", 171) == "171", "a lifted cap goes back to the screen's rate");
    expect(rs::with_frame_cap(xml, rs::kUncapped, {}) == xml, "a file without the cap is left alone");

    const auto above = [](const char* cap) {
        const QString file = QStringLiteral("<int name=\"FramerateCap\">%1</int>").arg(QLatin1String(cap));
        return rs::cap_above_screens(file, {60, 144});
    };
    expect(above("250"), "a cap above every screen's rate counts under VSync");
    expect(!above("144") && !above("60") && !above("-1"), "a cap a screen keeps to does not");
    expect(!above("9999"), "a cap Stud lifted itself does not");
    expect(!rs::cap_above_screens(xml, {60}), "a file without the cap has none");

    return finish("roblox_settings_test");
}
