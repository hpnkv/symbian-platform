// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <absl/base/nullability.h>

#include "symbian/api/display/window_surface.h"
#ifdef SYMBIAN_SDL_GPU
#include "symbian/api/display/gles_window_context.h"
#endif
#ifdef SYMBIAN_SDL3_APP
#include "gl_presenter.h"
#include "screen_keyboard.h"
#endif

extern "C" {
#include "SDL_internal.h"
#include "SDL_keyboard_c.h"
#include "SDL_mouse_c.h"
#include "SDL_sysvideo.h"
#include "SDL_touch_c.h"
#include "SDL_windowevents_c.h"
}

#ifdef SYMBIAN_SDL3_APP
#include "app_config.h"
#include "volume.h"
#endif

namespace {

using symbian::api::display::WindowInput;
using symbian::api::display::WindowInputKind;
using symbian::api::display::WindowSize;

// Room left in the 96-character AppArc window group name after the status
// and UID fields.
constexpr std::size_t kMaxTaskCaption = 80;

#ifdef SYMBIAN_SDL3_APP
constexpr SDL_TouchID kTouchId = 1;
constexpr int kMaxPointers = 8;
constexpr int kScanIncVolume = 0xa2;
constexpr int kScanDecVolume = 0xa3;

// Window Server EStdKey scan codes to SDL scan codes.
SDL_Scancode ScancodeFromNative(int scan) {
  if (scan >= '1' && scan <= '9') {
    return static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (scan - '1'));
  }
  if (scan >= 'A' && scan <= 'Z') {
    return static_cast<SDL_Scancode>(SDL_SCANCODE_A + (scan - 'A'));
  }
  if (scan >= 0x60 && scan <= 0x6b) {
    return static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + (scan - 0x60));
  }
  switch (scan) {
    case '0': return SDL_SCANCODE_0;
    case 0x01: return SDL_SCANCODE_BACKSPACE;
    case 0x02: return SDL_SCANCODE_TAB;
    case 0x03: return SDL_SCANCODE_RETURN;
    case 0x04: return SDL_SCANCODE_ESCAPE;
    case 0x05: return SDL_SCANCODE_SPACE;
    case 0x06: return SDL_SCANCODE_PRINTSCREEN;
    case 0x07: return SDL_SCANCODE_PAUSE;
    case 0x08: return SDL_SCANCODE_HOME;
    case 0x09: return SDL_SCANCODE_END;
    case 0x0a: return SDL_SCANCODE_PAGEUP;
    case 0x0b: return SDL_SCANCODE_PAGEDOWN;
    case 0x0c: return SDL_SCANCODE_INSERT;
    case 0x0d: return SDL_SCANCODE_DELETE;
    case 0x0e: return SDL_SCANCODE_LEFT;
    case 0x0f: return SDL_SCANCODE_RIGHT;
    case 0x10: return SDL_SCANCODE_UP;
    case 0x11: return SDL_SCANCODE_DOWN;
    case 0x12: return SDL_SCANCODE_LSHIFT;
    case 0x13: return SDL_SCANCODE_RSHIFT;
    case 0x14: return SDL_SCANCODE_LALT;
    case 0x15: return SDL_SCANCODE_RALT;
    case 0x16: return SDL_SCANCODE_LCTRL;
    case 0x17: return SDL_SCANCODE_RCTRL;
    case 0x1a: return SDL_SCANCODE_CAPSLOCK;
    case 0x79: return SDL_SCANCODE_COMMA;
    case 0x7a: return SDL_SCANCODE_PERIOD;
    case 0x7b: return SDL_SCANCODE_SLASH;
    case 0x7c: return SDL_SCANCODE_BACKSLASH;
    case 0x7d: return SDL_SCANCODE_SEMICOLON;
    case 0x7e: return SDL_SCANCODE_APOSTROPHE;
    case 0x80: return SDL_SCANCODE_LEFTBRACKET;
    case 0x81: return SDL_SCANCODE_RIGHTBRACKET;
    case 0x82: return SDL_SCANCODE_MINUS;
    case 0x83: return SDL_SCANCODE_EQUALS;
    case 0x88: return SDL_SCANCODE_KP_ENTER;
    case 0x94: return SDL_SCANCODE_MENU;
    case 0xa4: return SDL_SCANCODE_SOFTLEFT;   // EStdKeyDevice0
    case 0xa5: return SDL_SCANCODE_AC_BACK;    // EStdKeyDevice1, right soft key
    case 0xa7: return SDL_SCANCODE_RETURN;     // EStdKeyDevice3, selection key
    case 0xc4: return SDL_SCANCODE_CALL;       // EStdKeyYes
    case 0xc5: return SDL_SCANCODE_ENDCALL;    // EStdKeyNo
    default: return SDL_SCANCODE_UNKNOWN;
  }
}

// Window Server key codes in this range name function keys, not text.
bool IsTextCharacter(std::uint32_t code) {
  return code >= 0x20 && code != 0x7f && (code < 0xe000 || code > 0xf8ff) &&
         code <= 0x10ffff;
}
#endif

class VideoOwner final {
 public:
#ifdef SYMBIAN_SDL3_APP
  // Keyboard focus sends the window focus events and sets
  // SDL_WINDOW_INPUT_FOCUS, which apps read to pause in the background.
  void SetFocus(bool focused) {
    SDL_Window* absl_nullable const target = focused ? window_ : nullptr;
    SDL_SetKeyboardFocus(target);
    SDL_SetMouseFocus(target);
  }
#endif

  // The title names the window group, which the task switcher lists by UID
  // and caption.
  bool Open(SDL_Window* absl_nonnull window, std::string_view title) {
    if (window_ != nullptr) {
      return SDL_SetError("Only one window is supported");
    }
    symbian::api::display::WindowSurfaceOptions options;
#ifdef SYMBIAN_SDL3_APP
    landscape_ = SymbianSdlLandscape() != 0;
    second_touch_right_click_ = SymbianSdlSecondTouchRightClick() != 0;
    options = {.multi_touch = true,
               .prefer_landscape = landscape_,
               .characters = true};
#endif
    auto surface = symbian::api::display::WindowSurface::Create(
        title.substr(0, kMaxTaskCaption), options);
    if (!surface.ok()) {
      return SDL_SetError("Window open: %s", surface.status().message().data());
    }
    surface_ = std::move(*surface);
    const WindowSize size = LogicalSize();
    window->x = 0;
    window->y = 0;
    window->w = size.width;
    window->h = size.height;
    window->windowed.w = size.width;
    window->windowed.h = size.height;
    window->floating.w = size.width;
    window->floating.h = size.height;
    window->pending.w = size.width;
    window->pending.h = size.height;
    window_ = window;
#ifdef SYMBIAN_SDL3_APP
    SetFocus(true);
#endif
    return true;
  }

  bool CreateFramebuffer(SDL_PixelFormat* absl_nonnull format,
                         void* absl_nullable* absl_nonnull pixels,
                         int* absl_nonnull pitch) {
    if (!surface_) {
      return SDL_SetError("Window is closed");
    }
    auto frame = surface_->CreateRgb565Frame();
    if (!frame.ok()) {
      return SDL_SetError("Framebuffer: %s", frame.status().message().data());
    }
    *format = SDL_PIXELFORMAT_RGB565;
    *pixels = frame->pixels.data();
    *pitch = frame->pitch_bytes;
    return true;
  }

  bool Present() {
    if (!surface_) {
      return SDL_SetError("Window is closed");
    }
    if (const absl::Status status = surface_->Present(); !status.ok()) {
      return SDL_SetError("Present: %s", status.message().data());
    }
    return true;
  }

  void Pump() {
    if (window_ == nullptr) {
      return;
    }
    for (int count = 0; count < 32; ++count) {
      auto input = surface_->PollInput();
      if (!input.ok()) {
        SDL_SetError("Input: %s", input.status().message().data());
        return;
      }
      if (!input->has_value()) {
        return;
      }
      const WindowInput& event = **input;
      switch (event.kind) {
        case WindowInputKind::kPointerMove:
        case WindowInputKind::kPointerDown:
        case WindowInputKind::kPointerUp:
          Pointer(event);
          break;
        case WindowInputKind::kKeyDown:
        case WindowInputKind::kKeyUp:
          Key(event);
          break;
#ifdef SYMBIAN_SDL3_APP
        case WindowInputKind::kCharacter:
          Character(event);
          break;
#endif
        case WindowInputKind::kFocusGained:
        case WindowInputKind::kFocusLost:
#ifdef SYMBIAN_SDL3_APP
          SetFocus(event.kind == WindowInputKind::kFocusGained);
#else
          SDL_SendWindowEvent(window_,
                              event.kind == WindowInputKind::kFocusGained
                                  ? SDL_EVENT_WINDOW_FOCUS_GAINED
                                  : SDL_EVENT_WINDOW_FOCUS_LOST,
                              0, 0);
#endif
          break;
        case WindowInputKind::kCloseRequested:
          SDL_SendWindowEvent(window_, SDL_EVENT_WINDOW_CLOSE_REQUESTED, 0, 0);
          break;
#ifdef SYMBIAN_SDL3_APP
        case WindowInputKind::kDisplayChanged:
          DisplayChanged();
          break;
#endif
        default:
          break;
      }
    }
  }

  void Close() {
#ifdef SYMBIAN_SDL3_APP
    if (gpu_context_.has_value()) {
      presenter_.Release();
    }
    presenter_.Abandon();
    keyboard_.Hide();
#endif
#ifdef SYMBIAN_SDL_GPU
    gpu_context_.reset();
#endif
    surface_.reset();
    window_ = nullptr;
  }

  void DestroyFramebuffer() {
    if (surface_.has_value()) {
      surface_->DestroyFrame();
    }
  }

#ifdef SYMBIAN_SDL_GPU
  SDL_GLContext CreateGlContext() {
    if (window_ == nullptr || gpu_context_.has_value()) {
      SDL_SetError("OpenGL ES window unavailable or context already open");
      return nullptr;
    }
#ifdef SYMBIAN_SDL3_APP
    const SDL_VideoDevice* absl_nullable device = SDL_GetVideoDevice();
    symbian::api::display::GlesContextFormat format;
    if (device != nullptr && device->gl_config.red_size > 5) {
      format = {.red_bits = device->gl_config.red_size,
                .green_bits = device->gl_config.green_size,
                .blue_bits = device->gl_config.blue_size,
                .depth_bits = device->gl_config.depth_size};
    }
    auto context = symbian::api::display::GlesWindowContext::Create(
        &*surface_, 2, format);
    if (!context.ok()) {
      context = symbian::api::display::GlesWindowContext::Create(&*surface_, 2);
    }
#else
    auto context = symbian::api::display::GlesWindowContext::Create(&*surface_, 2);
#endif
    if (!context.ok()) {
      SDL_SetError("OpenGL ES: %s", context.status().message().data());
      return nullptr;
    }
    gpu_context_ = std::move(*context);
    return reinterpret_cast<SDL_GLContext>(GpuContext());
  }

  bool MakeCurrent(SDL_GLContext context) {
    if (context == nullptr && gpu_context_.has_value()) {
      return GlStatus(gpu_context_->ClearCurrent());
    }
    if (context != reinterpret_cast<SDL_GLContext>(GpuContext()) ||
        !gpu_context_) {
      return SDL_SetError("Unknown OpenGL ES context");
    }
    if (!GlStatus(gpu_context_->MakeCurrent())) {
      return false;
    }
#ifdef SYMBIAN_SDL3_APP
    ConfigurePresenter();
#endif
    return true;
  }

  bool Swap() {
    if (!gpu_context_) {
      return SDL_SetError("OpenGL ES context unavailable");
    }
#ifdef SYMBIAN_SDL3_APP
    overlay_.clear();
    keyboard_.Draw(window_->w, window_->h, &overlay_);
    presenter_.BeforeSwap(overlay_);
    const absl::Status status = gpu_context_->Swap();
    presenter_.AfterSwap();
    // ScreenPlay may resize the EGL buffers at a swap after a layout change.
    ConfigurePresenter();
    return GlStatus(status);
#else
    return GlStatus(gpu_context_->Swap());
#endif
  }

#ifdef SYMBIAN_SDL3_APP
  void ShowScreenKeyboard() {
    keyboard_.Show();
#ifdef SYMBIAN_SDL3_SCREEN_KEYBOARD_STATE
    SDL_SendScreenKeyboardShown();
#endif
  }

  void HideScreenKeyboard() {
    keyboard_.Hide();
#ifdef SYMBIAN_SDL3_SCREEN_KEYBOARD_STATE
    SDL_SendScreenKeyboardHidden();
#endif
  }

  bool ScreenKeyboardShown() const { return keyboard_.shown(); }
#endif

  bool SetSwapInterval(int interval) {
    return !gpu_context_
               ? SDL_SetError("OpenGL ES context unavailable")
               : GlStatus(gpu_context_->SetSwapInterval(interval));
  }

  bool GetSwapInterval(int* absl_nonnull interval) const {
    if (!gpu_context_) {
      return SDL_SetError("OpenGL ES context unavailable");
    }
    *interval = gpu_context_->swap_interval();
    return true;
  }

  bool DeleteContext(SDL_GLContext context) {
    if (context != reinterpret_cast<SDL_GLContext>(GpuContext())) {
      return SDL_SetError("Unknown OpenGL ES context");
    }
#ifdef SYMBIAN_SDL3_APP
    presenter_.Release();
#endif
    gpu_context_.reset();
    return true;
  }
#endif

 private:
  WindowSize LogicalSize() const {
    WindowSize size = surface_->size();
#ifdef SYMBIAN_SDL3_APP
    if (landscape_ && size.height > size.width) {
      std::swap(size.width, size.height);
    }
#endif
    return size;
  }

#ifdef SYMBIAN_SDL3_APP
  struct Contact {
    bool active = false;
    bool keyboard = false;
  };

  // Window Server coordinates to app coordinates.
  void MapPointer(const WindowInput& event, float* absl_nonnull x,
                  float* absl_nonnull y) const {
    const WindowSize native = surface_->size();
    *x = static_cast<float>(event.x);
    *y = static_cast<float>(event.y);
    if (landscape_ && native.height > native.width) {
      *x = static_cast<float>(event.y);
      *y = static_cast<float>(native.width - 1 - event.x);
    }
  }

  void Pointer(const WindowInput& event) {
    if (event.pointer < 0 || event.pointer >= kMaxPointers) {
      return;
    }
    float x = 0;
    float y = 0;
    MapPointer(event, &x, &y);
    Contact& contact = contacts_[event.pointer];
    const bool down = event.kind == WindowInputKind::kPointerDown;
    const bool up = event.kind == WindowInputKind::kPointerUp;
    if (down) {
      contact = {.active = true,
                 .keyboard = KeyboardContains(static_cast<int>(x),
                                              static_cast<int>(y))};
    }
    if (!contact.active) {
      return;
    }
    if (contact.keyboard) {
      if (down) {
        KeyboardPress(static_cast<int>(x), static_cast<int>(y));
      }
      if (up) {
        contact = {};
      }
      return;
    }
    const float width = static_cast<float>(std::max(window_->w, 1));
    const float height = static_cast<float>(std::max(window_->h, 1));
    const float normal_x = std::clamp(x / width, 0.0F, 1.0F);
    const float normal_y = std::clamp(y / height, 0.0F, 1.0F);
    const SDL_FingerID finger = static_cast<SDL_FingerID>(event.pointer + 1);
    if (down || up) {
      SDL_SendTouch(0, kTouchId, finger, window_,
                    down ? SDL_EVENT_FINGER_DOWN : SDL_EVENT_FINGER_UP,
                    normal_x, normal_y, down ? 1.0F : 0.0F);
    } else {
      SDL_SendTouchMotion(0, kTouchId, finger, window_, normal_x, normal_y,
                          1.0F);
    }
    if (up) {
      contact = {};
      // A tap by another finger while the first is held acts as a right
      // click for mouse-driven apps.
      if (second_touch_right_click_ && event.pointer != primary_ &&
          primary_ >= 0) {
        SDL_SendMouseButton(0, window_, SDL_TOUCH_MOUSEID, SDL_BUTTON_RIGHT,
                            true);
        SDL_SendMouseButton(0, window_, SDL_TOUCH_MOUSEID, SDL_BUTTON_RIGHT,
                            false);
      }
      if (event.pointer == primary_) {
        primary_ = -1;
      }
    } else if (down && primary_ < 0) {
      primary_ = event.pointer;
    }
  }

  void Key(const WindowInput& event) {
    const bool down = event.kind == WindowInputKind::kKeyDown;
    if (event.scan_code == kScanIncVolume || event.scan_code == kScanDecVolume) {
      if (down) {
        symbian::sdl3::StepVolume(event.scan_code == kScanIncVolume ? 1 : -1,
                                  symbian::sdl3::VolumeSource::kWindowServer);
      }
      return;
    }
    const SDL_Scancode scancode = ScancodeFromNative(event.scan_code);
    if (scancode != SDL_SCANCODE_UNKNOWN) {
      SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, event.scan_code,
                          scancode, down);
    }
  }

  void Character(const WindowInput& event) {
    if (event.scan_code == kScanIncVolume || event.scan_code == kScanDecVolume) {
      // Window Server repeats a held key as characters only.
      if (event.repeats > 0) {
        symbian::sdl3::StepVolume(event.scan_code == kScanIncVolume ? 1 : -1,
                                  symbian::sdl3::VolumeSource::kWindowServer);
      }
      return;
    }
    if (!IsTextCharacter(event.character) || !SDL_TextInputActive(window_)) {
      return;
    }
    char text[5] = {};
    SDL_UCS4ToUTF8(event.character, text);
    SDL_SendKeyboardText(text);
  }

  bool KeyboardContains(int x, int y) const {
    return keyboard_.Contains(x, y, window_->w, window_->h);
  }

  void KeyboardPress(int x, int y) {
    const auto result = keyboard_.Press(x, y, window_->w, window_->h);
    using Action = symbian::sdl3::ScreenKeyboard::Action;
    switch (result.action) {
      case Action::kText:
        SDL_SendKeyboardText(result.text);
        break;
      case Action::kBackspace:
      case Action::kReturn: {
        const SDL_Scancode scancode = result.action == Action::kBackspace
                                          ? SDL_SCANCODE_BACKSPACE
                                          : SDL_SCANCODE_RETURN;
        SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, 0, scancode, true);
        SDL_SendKeyboardKey(0, SDL_DEFAULT_KEYBOARD_ID, 0, scancode, false);
        break;
      }
      default:
        break;
    }
#ifdef SYMBIAN_SDL3_SCREEN_KEYBOARD_STATE
    if (!keyboard_.shown()) {
      SDL_SendScreenKeyboardHidden();
    }
#endif
  }

  void ConfigurePresenter() {
    if (!gpu_context_ || window_ == nullptr) {
      return;
    }
    auto size = gpu_context_->SurfaceSize();
    if (size.ok()) {
      presenter_.Configure(window_->w, window_->h, size->width, size->height);
    }
  }
#else
  void Pointer(const WindowInput& event) {
    SDL_SendMouseMotion(0, window_, 0, false, static_cast<float>(event.x),
                        static_cast<float>(event.y));
    if (event.kind != WindowInputKind::kPointerMove) {
      SDL_SendMouseButton(0, window_, 0, SDL_BUTTON_LEFT,
                          event.kind == WindowInputKind::kPointerDown);
    }
  }

  void Key(const WindowInput& event) {
    using symbian::api::display::WindowKey;
    SDL_Scancode key = SDL_SCANCODE_UNKNOWN;
    switch (event.key) {
      case WindowKey::kEscape:
      case WindowKey::kBackspace: key = SDL_SCANCODE_ESCAPE; break;
      case WindowKey::kLeft: key = SDL_SCANCODE_LEFT; break;
      case WindowKey::kRight: key = SDL_SCANCODE_RIGHT; break;
      case WindowKey::kUp: key = SDL_SCANCODE_UP; break;
      case WindowKey::kDown: key = SDL_SCANCODE_DOWN; break;
      case WindowKey::kEnter:
      case WindowKey::kSelect: key = SDL_SCANCODE_RETURN; break;
      default: break;
    }
    if (key != SDL_SCANCODE_UNKNOWN) {
      SDL_SendKeyboardKey(0, 0, 0, key,
                          event.kind == WindowInputKind::kKeyDown);
    }
  }
#endif

#ifdef SYMBIAN_SDL3_APP
  void DisplayChanged() {
    const WindowSize size = LogicalSize();
    if (size.width != window_->w || size.height != window_->h) {
      SDL_SendWindowEvent(window_, SDL_EVENT_WINDOW_RESIZED, size.width,
                          size.height);
    }
  }
#endif

#ifdef SYMBIAN_SDL_GPU
  static bool GlStatus(const absl::Status& status) {
    return status.ok() ? true
                       : SDL_SetError("OpenGL ES: %s", status.message().data());
  }

  symbian::api::display::GlesWindowContext* absl_nullable GpuContext() {
    return gpu_context_ ? &*gpu_context_ : nullptr;
  }

  std::optional<symbian::api::display::GlesWindowContext> gpu_context_;
#endif
#ifdef SYMBIAN_SDL3_APP
  symbian::sdl3::GlPresenter presenter_;
  symbian::sdl3::ScreenKeyboard keyboard_;
  std::vector<symbian::sdl3::OverlayRect> overlay_;
  std::array<Contact, kMaxPointers> contacts_{};
  int primary_ = -1;
  bool landscape_ = false;
  bool second_touch_right_click_ = false;
#endif
  std::optional<symbian::api::display::WindowSurface> surface_;
  SDL_Window* absl_nullable window_ = nullptr;
};

VideoOwner* absl_nonnull Owner(SDL_VideoDevice* absl_nonnull device) {
  return reinterpret_cast<VideoOwner*>(device->internal);
}

bool VideoInit(SDL_VideoDevice* absl_nonnull device) {
#ifndef SYMBIAN_SDL_GPU
  SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "software");
#endif
  SDL_DisplayMode mode = {};
  mode.format = SDL_PIXELFORMAT_RGB565;
  auto size = symbian::api::display::WindowSurface::PrimarySize();
  if (!size.ok()) {
    return SDL_SetError("Display: %s", size.status().message().data());
  }
  mode.w = size->width;
  mode.h = size->height;
#ifdef SYMBIAN_SDL3_APP
  if (SymbianSdlLandscape() != 0 && mode.h > mode.w) {
    std::swap(mode.w, mode.h);
  }
#endif
  const std::uint32_t refresh_rate =
      symbian::api::display::WindowSurface::PrimaryRefreshRateHz().value_or(0);
  mode.refresh_rate = static_cast<float>(refresh_rate);
  mode.refresh_rate_numerator = static_cast<int>(refresh_rate);
  mode.refresh_rate_denominator = refresh_rate == 0 ? 0 : 1;
  if (SDL_AddBasicVideoDisplay(&mode) == 0) {
    return false;
  }
#ifdef SYMBIAN_SDL3_APP
  return SDL_AddTouch(kTouchId, SDL_TOUCH_DEVICE_DIRECT, "touchscreen") >= 0;
#else
  return true;
#endif
}

void VideoQuit(SDL_VideoDevice* absl_nonnull device) {
  Owner(device)->Close();
#ifdef SYMBIAN_SDL3_APP
  SDL_DelTouch(kTouchId);
#endif
}

bool CreateWindow(SDL_VideoDevice* absl_nonnull device,
                  SDL_Window* absl_nonnull window, SDL_PropertiesID props) {
  // SDL assigns window->title only after this callback returns.
  const char* absl_nullable title =
      SDL_GetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING,
                            window->title);
  return Owner(device)->Open(window, title == nullptr ? "" : title);
}

void DestroyWindow(SDL_VideoDevice* absl_nonnull device,
                   SDL_Window* absl_nonnull window) {
  Owner(device)->Close();
}

bool CreateFramebuffer(SDL_VideoDevice* absl_nonnull device,
                       SDL_Window* absl_nonnull window,
                       SDL_PixelFormat* absl_nonnull format,
                       void* absl_nullable* absl_nonnull pixels,
                       int* absl_nonnull pitch) {
  return Owner(device)->CreateFramebuffer(format, pixels, pitch);
}

bool UpdateFramebuffer(SDL_VideoDevice* absl_nonnull device,
                       SDL_Window* absl_nonnull window,
                       const SDL_Rect* absl_nullable rects, int count) {
  return Owner(device)->Present();
}

void DestroyFramebuffer(SDL_VideoDevice* absl_nonnull device,
                        SDL_Window* absl_nonnull window) {
  Owner(device)->DestroyFramebuffer();
}

void PumpEvents(SDL_VideoDevice* absl_nonnull device) {
  Owner(device)->Pump();
}

#ifdef SYMBIAN_SDL_GPU
bool GlLoadLibrary(SDL_VideoDevice* absl_nonnull device,
                   const char* absl_nullable path) {
  return true;
}

SDL_FunctionPointer absl_nullable GlGetProcAddress(
    SDL_VideoDevice* absl_nonnull device, const char* absl_nonnull name) {
#ifdef SYMBIAN_SDL3_APP
  if (SDL_strcmp(name, "glBindFramebuffer") == 0) {
    return reinterpret_cast<SDL_FunctionPointer>(
        &symbian::sdl3::GlPresenter::BindFramebuffer);
  }
#endif
  return reinterpret_cast<SDL_FunctionPointer>(
      symbian::api::display::GlesWindowContext::GetProcAddress(name));
}

void GlUnloadLibrary(SDL_VideoDevice* absl_nonnull device) {}

SDL_GLContext GlCreateContext(SDL_VideoDevice* absl_nonnull device,
                              SDL_Window* absl_nonnull window) {
  return Owner(device)->CreateGlContext();
}

bool GlMakeCurrent(SDL_VideoDevice* absl_nonnull device,
                   SDL_Window* absl_nullable window, SDL_GLContext context) {
  return Owner(device)->MakeCurrent(context);
}

bool GlSetSwapInterval(SDL_VideoDevice* absl_nonnull device, int interval) {
  return Owner(device)->SetSwapInterval(interval);
}

bool GlGetSwapInterval(SDL_VideoDevice* absl_nonnull device,
                       int* absl_nonnull interval) {
  return Owner(device)->GetSwapInterval(interval);
}

bool GlSwapWindow(SDL_VideoDevice* absl_nonnull device,
                  SDL_Window* absl_nonnull window) {
  return Owner(device)->Swap();
}

bool GlDeleteContext(SDL_VideoDevice* absl_nonnull device,
                     SDL_GLContext context) {
  return Owner(device)->DeleteContext(context);
}

void GlDefaultProfile(SDL_VideoDevice* absl_nonnull device,
                      int* absl_nonnull mask, int* absl_nonnull major,
                      int* absl_nonnull minor) {
  *mask = SDL_GL_CONTEXT_PROFILE_ES;
  *major = 2;
  *minor = 0;
}
#endif

#ifdef SYMBIAN_SDL3_APP
bool HasScreenKeyboardSupport(SDL_VideoDevice* absl_nonnull device) {
  return true;
}

void ShowScreenKeyboard(SDL_VideoDevice* absl_nonnull device,
                        SDL_Window* absl_nonnull window,
                        SDL_PropertiesID props) {
  Owner(device)->ShowScreenKeyboard();
}

void HideScreenKeyboard(SDL_VideoDevice* absl_nonnull device,
                        SDL_Window* absl_nonnull window) {
  Owner(device)->HideScreenKeyboard();
}

#ifndef SYMBIAN_SDL3_SCREEN_KEYBOARD_STATE
bool IsScreenKeyboardShown(SDL_VideoDevice* absl_nonnull device,
                           SDL_Window* absl_nonnull window) {
  return Owner(device)->ScreenKeyboardShown();
}
#endif
#endif

void DeleteDevice(SDL_VideoDevice* absl_nonnull device) {
  delete Owner(device);
  SDL_free(device);
}

SDL_VideoDevice* absl_nullable CreateDevice() {
  auto* absl_nullable device =
      static_cast<SDL_VideoDevice*>(SDL_calloc(1, sizeof(SDL_VideoDevice)));
  if (device == nullptr) {
    return nullptr;
  }
  auto* absl_nullable owner = new (std::nothrow) VideoOwner;
  if (owner == nullptr) {
    SDL_free(device);
    SDL_OutOfMemory();
    return nullptr;
  }
  device->internal = reinterpret_cast<SDL_VideoData*>(owner);
  device->VideoInit = VideoInit;
  device->VideoQuit = VideoQuit;
  device->CreateSDLWindow = CreateWindow;
  device->DestroyWindow = DestroyWindow;
  device->CreateWindowFramebuffer = CreateFramebuffer;
  device->UpdateWindowFramebuffer = UpdateFramebuffer;
  device->DestroyWindowFramebuffer = DestroyFramebuffer;
  device->PumpEvents = PumpEvents;
#ifdef SYMBIAN_SDL_GPU
  device->GL_LoadLibrary = GlLoadLibrary;
  device->GL_GetProcAddress = GlGetProcAddress;
  device->GL_UnloadLibrary = GlUnloadLibrary;
  device->GL_CreateContext = GlCreateContext;
  device->GL_MakeCurrent = GlMakeCurrent;
  device->GL_SetSwapInterval = GlSetSwapInterval;
  device->GL_GetSwapInterval = GlGetSwapInterval;
  device->GL_SwapWindow = GlSwapWindow;
  device->GL_DestroyContext = GlDeleteContext;
  device->GL_DefaultProfileConfig = GlDefaultProfile;
#endif
#ifdef SYMBIAN_SDL3_APP
  device->HasScreenKeyboardSupport = HasScreenKeyboardSupport;
  device->ShowScreenKeyboard = ShowScreenKeyboard;
  device->HideScreenKeyboard = HideScreenKeyboard;
#ifndef SYMBIAN_SDL3_SCREEN_KEYBOARD_STATE
  device->IsScreenKeyboardShown = IsScreenKeyboardShown;
#endif
#endif
  device->free = DeleteDevice;
  return device;
}

}  // namespace

extern "C" VideoBootStrap SYMBIAN_bootstrap = {.name = "symbian",
                                               .desc = "Symbian Window Server",
                                               .create = CreateDevice,
                                               .ShowMessageBox = nullptr,
                                               .is_preferred = false};
