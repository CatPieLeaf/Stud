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

QString said(const char* text) { return QCoreApplication::translate("stud::ui::KeyMapEditor", text); }

// `label` is SDL's name for what is printed on a face button.
QString button_name(int button, int label) {
    static const char* const kLabels[] = {nullptr, "A", "B", "X", "Y", "Cross", "Circle", "Square", "Triangle"};
    static const char* const kNames[] = {
        "Bottom button", "Right button", "Left button", "Top button", "Back", "Guide", "Start", "Left stick press", "Right stick press",
        "Left bumper", "Right bumper", "D-pad up", "D-pad down", "D-pad left", "D-pad right", nullptr,
        "Right paddle 1", "Left paddle 1", "Right paddle 2", "Left paddle 2", "Touchpad press"};
    if (label > 0 && label < int(std::size(kLabels))) return said(kLabels[label]);
    if (button < int(std::size(kNames)) && kNames[button] != nullptr) return said(kNames[button]);
    return said("Button %1").arg(button + 1);
}

QString half_name(int half) {
    static const char* const kNames[] = {"Left stick right", "Left stick left", "Left stick down", "Left stick up",
                                         "Right stick right", "Right stick left", "Right stick down", "Right stick up",
                                         "Left trigger", nullptr, "Right trigger", nullptr};
    return said(kNames[half]);
}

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
        press.name = said("Controller %1").arg(press.code < kAxes
                                                   ? button_name(press.code, sdl_->GetGamepadButtonLabel(gamepad, press.code))
                                                   : half_name(press.code - kAxes));
    }
    return press;
}

}
