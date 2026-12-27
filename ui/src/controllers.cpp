#include "controllers.h"

#include <QCoreApplication>
#include <QList>

#include <dlfcn.h>

#include <cstdint>
#include <iterator>

namespace stud::ui {

namespace {

constexpr uint32_t kInitGamepad = 0x2000;
constexpr int kButtons = 26, kAxisCount = 6;

struct Names {
    Q_DECLARE_TR_FUNCTIONS(stud::ui::KeyMapEditor)
public:
    // `label` is SDL's name for what is printed on a face button.
    static QString button_name(int button, int label) {
        static const char* const kLabels[] = {nullptr, "A", "B", "X", "Y", QT_TR_NOOP("Cross"), QT_TR_NOOP("Circle"), QT_TR_NOOP("Square"), QT_TR_NOOP("Triangle")};
        static const char* const kNames[] = {
            QT_TR_NOOP("Bottom button"), QT_TR_NOOP("Right button"), QT_TR_NOOP("Left button"), QT_TR_NOOP("Top button"), QT_TR_NOOP("Back"), QT_TR_NOOP("Guide"), QT_TR_NOOP("Start"), QT_TR_NOOP("Left stick press"), QT_TR_NOOP("Right stick press"),
            QT_TR_NOOP("Left bumper"), QT_TR_NOOP("Right bumper"), QT_TR_NOOP("D-pad up"), QT_TR_NOOP("D-pad down"), QT_TR_NOOP("D-pad left"), QT_TR_NOOP("D-pad right"), nullptr,
            QT_TR_NOOP("Right paddle 1"), QT_TR_NOOP("Left paddle 1"), QT_TR_NOOP("Right paddle 2"), QT_TR_NOOP("Left paddle 2"), QT_TR_NOOP("Touchpad press")};
        if (label > 0 && label < int(std::size(kLabels))) return tr(kLabels[label]);
        if (button < int(std::size(kNames)) && kNames[button] != nullptr) return tr(kNames[button]);
        return tr("Button %1").arg(button + 1);
    }

    static QString half_name(int half) {
        static const char* const kNames[] = {QT_TR_NOOP("Left stick right"), QT_TR_NOOP("Left stick left"), QT_TR_NOOP("Left stick down"), QT_TR_NOOP("Left stick up"),
                                             QT_TR_NOOP("Right stick right"), QT_TR_NOOP("Right stick left"), QT_TR_NOOP("Right stick down"), QT_TR_NOOP("Right stick up"),
                                             QT_TR_NOOP("Left trigger"), nullptr, QT_TR_NOOP("Right trigger"), nullptr};
        return tr(kNames[half]);
    }
};

}

struct Controllers::Sdl {
    bool (*SetHint)(const char*, const char*);
    bool (*InitSubSystem)(uint32_t);
    void (*QuitSubSystem)(uint32_t);
    uint32_t* (*GetGamepads)(int*);
    void (*free)(void*);
    void* (*OpenGamepad)(uint32_t);
    void (*CloseGamepad)(void*);
    void (*UpdateGamepads)();
    bool (*GetGamepadButton)(void*, int);
    int16_t (*GetGamepadAxis)(void*, int);
    int (*GetGamepadButtonLabel)(void*, int);

    bool load() {
        void* library = dlopen("libSDL3.so.0", RTLD_NOW | RTLD_LOCAL);
        if (library == nullptr) return false;
        const auto find = [library](auto& function, const char* name) {
            function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(dlsym(library, name));
            return function != nullptr;
        };
        return find(SetHint, "SDL_SetHint") && find(InitSubSystem, "SDL_InitSubSystem") && find(QuitSubSystem, "SDL_QuitSubSystem") &&
               find(GetGamepads, "SDL_GetGamepads") && find(free, "SDL_free") && find(OpenGamepad, "SDL_OpenGamepad") &&
               find(CloseGamepad, "SDL_CloseGamepad") && find(UpdateGamepads, "SDL_UpdateGamepads") &&
               find(GetGamepadButton, "SDL_GetGamepadButton") && find(GetGamepadAxis, "SDL_GetGamepadAxis") &&
               find(GetGamepadButtonLabel, "SDL_GetGamepadButtonLabel");
    }
};

Controllers::Controllers() : sdl_(std::make_unique<Sdl>()) {
    if (!sdl_->load()) {
        sdl_.reset();
        return;
    }
    // The window is Qt's, so to SDL Stud is never in front; and Ctrl+C stays Stud's.
    sdl_->SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
    sdl_->SetHint("SDL_NO_SIGNAL_HANDLERS", "1");
    if (!sdl_->InitSubSystem(kInitGamepad)) sdl_.reset();
}

Controllers::~Controllers() {
    if (sdl_ == nullptr) return;
    for (void* gamepad : std::as_const(open_)) sdl_->CloseGamepad(gamepad);
    sdl_->QuitSubSystem(kInitGamepad);
}

Controllers::Press Controllers::pressed() {
    Press press;
    if (sdl_ == nullptr) return press;
    sdl_->UpdateGamepads();
    int count = 0;
    uint32_t* listed = sdl_->GetGamepads(&count);
    const QList<quint32> ids(listed, listed == nullptr ? listed : listed + count);
    sdl_->free(listed);
    for (const quint32 id : open_.keys()) {
        if (ids.contains(id)) continue;
        sdl_->CloseGamepad(open_.take(id));
        held_.remove(id);
    }
    for (const quint32 id : ids) {
        if (!open_.contains(id)) {
            if (void* opened = sdl_->OpenGamepad(id)) open_.insert(id, opened);
        }
        void* gamepad = open_.value(id);
        if (gamepad == nullptr) continue;
        quint64 held = 0;
        for (int button = 0; button < kButtons; ++button) {
            if (sdl_->GetGamepadButton(gamepad, button)) held |= quint64(1) << button;
        }
        for (int axis = 0; axis < kAxisCount; ++axis) {
            // From halfway, as Rosemary counts it: a resting stick is never at 0.
            const int value = sdl_->GetGamepadAxis(gamepad, axis);
            if (value > INT16_MAX / 2) held |= quint64(1) << (kAxes + 2 * axis);
            if (value < -INT16_MAX / 2) held |= quint64(1) << (kAxes + 2 * axis + 1);
        }
        // What was held before the first look doesn't count.
        const quint64 fresh = held_.contains(id) ? held & ~held_.value(id) : 0;
        held_.insert(id, held);
        if (fresh == 0 || press.code >= 0) continue;
        press.code = qCountTrailingZeroBits(fresh);
        press.name = Names::tr("Controller %1").arg(press.code < kAxes
                                                   ? Names::button_name(press.code, sdl_->GetGamepadButtonLabel(gamepad, press.code))
                                                   : Names::half_name(press.code - kAxes));
    }
    return press;
}

}
