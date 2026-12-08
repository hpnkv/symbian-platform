// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include "symbian/api/display/gles_window_context.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <new>
#include <string>
#include <utility>

#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <e32std.h>

namespace symbian::api::display {
namespace {

const char* absl_nonnull EglErrorName(EGLint error) {
  switch (error) {
    case EGL_BAD_ACCESS:
      return "BAD_ACCESS";
    case EGL_BAD_ALLOC:
      return "BAD_ALLOC";
    case EGL_BAD_ATTRIBUTE:
      return "BAD_ATTRIBUTE";
    case EGL_BAD_CONFIG:
      return "BAD_CONFIG";
    case EGL_BAD_CONTEXT:
      return "BAD_CONTEXT";
    case EGL_BAD_CURRENT_SURFACE:
      return "BAD_CURRENT_SURFACE";
    case EGL_BAD_DISPLAY:
      return "BAD_DISPLAY";
    case EGL_BAD_MATCH:
      return "BAD_MATCH";
    case EGL_BAD_NATIVE_PIXMAP:
      return "BAD_NATIVE_PIXMAP";
    case EGL_BAD_NATIVE_WINDOW:
      return "BAD_NATIVE_WINDOW";
    case EGL_BAD_PARAMETER:
      return "BAD_PARAMETER";
    case EGL_BAD_SURFACE:
      return "BAD_SURFACE";
    case EGL_CONTEXT_LOST:
      return "CONTEXT_LOST";
    default:
      return "UNKNOWN";
  }
}

absl::Status EglFailure(const char* absl_nonnull stage) {
  const EGLint error = eglGetError();
  std::string message(stage);
  message += ": ";
  message += EglErrorName(error);
  return absl::UnavailableError(message);
}

}  // namespace

struct GlesWindowContext::Impl {
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLSurface surface = EGL_NO_SURFACE;
  EGLContext context = EGL_NO_CONTEXT;
  EGLConfig config = 0;
  void* absl_nullable native_window = nullptr;
  bool initialized = false;
  bool current = false;
  bool measure_frames = false;
  int swap_interval = 0;
  GlesFrameMetrics metrics;

  void Close() {
    if (display != EGL_NO_DISPLAY) {
      if (current) {
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      }
      if (context != EGL_NO_CONTEXT) {
        eglDestroyContext(display, context);
      }
      if (surface != EGL_NO_SURFACE) {
        eglDestroySurface(display, surface);
      }
      if (initialized) {
        eglTerminate(display);
      }
    }
    display = EGL_NO_DISPLAY;
    surface = EGL_NO_SURFACE;
    context = EGL_NO_CONTEXT;
    config = 0;
    native_window = nullptr;
    initialized = false;
    current = false;
    swap_interval = 0;
  }
};

GlesWindowContext::GlesWindowContext() : impl_(new (std::nothrow) Impl) {}

GlesWindowContext::GlesWindowContext(GlesWindowContext&& other) noexcept
    : impl_(std::exchange(other.impl_, nullptr)) {}

GlesWindowContext& GlesWindowContext::operator=(
    GlesWindowContext&& other) noexcept {
  if (this != &other) {
    Close();
    delete impl_;
    impl_ = std::exchange(other.impl_, nullptr);
  }
  return *this;
}

absl::StatusOr<GlesWindowContext> GlesWindowContext::Create(
    WindowSurface* absl_nonnull window, int major_version,
    GlesContextFormat format) {
  void* absl_nullable native_window = window->NativeWindowHandle();
  if (native_window == nullptr) {
    return absl::InvalidArgumentError("open native window required");
  }
  return CreateForNativeWindow(native_window, major_version, format);
}

absl::StatusOr<GlesWindowContext> GlesWindowContext::CreateForNativeWindow(
    void* absl_nonnull native_window, int major_version,
    GlesContextFormat format, int alpha_bits) {
  GlesWindowContext result;
  if (result.impl_ == nullptr) {
    return absl::ResourceExhaustedError("EGL context owner allocation failed");
  }
  if (auto status =
          result.Open(native_window, major_version, format, alpha_bits);
      !status.ok()) {
    return status;
  }
  return result;
}

absl::StatusOr<std::unique_ptr<GlesWindowContext>>
GlesWindowContext::CreateUnique(WindowSurface* absl_nonnull window,
                                int major_version, GlesContextFormat format) {
  auto created = Create(window, major_version, format);
  if (!created.ok()) {
    return created.status();
  }
  std::unique_ptr<GlesWindowContext> owner(
      new (std::nothrow) GlesWindowContext(std::move(*created)));
  if (owner == nullptr) {
    return absl::ResourceExhaustedError("EGL context owner allocation failed");
  }
  return owner;
}

GlesWindowContext::~GlesWindowContext() {
  Close();
  delete impl_;
}

absl::Status GlesWindowContext::Open(void* absl_nonnull native_window,
                                     int major_version,
                                     GlesContextFormat format, int alpha_bits) {
  if (impl_ == nullptr) {
    return absl::ResourceExhaustedError("EGL owner allocation failed");
  }
  if (is_open()) {
    return absl::FailedPreconditionError("EGL context already open");
  }
  if (major_version != 2 || format.red_bits < 0 || format.green_bits < 0 ||
      format.blue_bits < 0 || format.depth_bits < 0 || alpha_bits < 0) {
    return absl::InvalidArgumentError("open window and OpenGL ES 2 required");
  }
  impl_->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  EGLint major = 0;
  if (EGLint minor = 0; impl_->display == EGL_NO_DISPLAY ||
                        !eglInitialize(impl_->display, &major, &minor)) {
    const absl::Status error = EglFailure("EGL display");
    impl_->Close();
    return error;
  }
  impl_->initialized = true;
  if (!eglBindAPI(EGL_OPENGL_ES_API)) {
    const absl::Status error = EglFailure("EGL API");
    impl_->Close();
    return error;
  }
  const EGLint attributes[] = {
      EGL_SURFACE_TYPE,   EGL_WINDOW_BIT,    EGL_RENDERABLE_TYPE,
      EGL_OPENGL_ES2_BIT, EGL_RED_SIZE,      format.red_bits,
      EGL_GREEN_SIZE,     format.green_bits, EGL_BLUE_SIZE,
      format.blue_bits,   EGL_DEPTH_SIZE,    format.depth_bits,
      EGL_ALPHA_SIZE,     alpha_bits,        EGL_NONE};
  EGLConfig config = 0;
  if (EGLint count = 0;
      !eglChooseConfig(impl_->display, attributes, &config, 1, &count) ||
      count == 0) {
    const absl::Status error =
        count == 0 ? absl::UnavailableError("EGL config: no ES2 window format")
                   : EglFailure("EGL config");
    impl_->Close();
    return error;
  }
  impl_->surface =
      eglCreateWindowSurface(impl_->display, config, native_window, nullptr);
  if (impl_->surface == EGL_NO_SURFACE) {
    const absl::Status error = EglFailure("EGL surface");
    impl_->Close();
    return error;
  }
  const EGLint context_attributes[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  impl_->context = eglCreateContext(impl_->display, config, EGL_NO_CONTEXT,
                                    context_attributes);
  if (impl_->context == EGL_NO_CONTEXT) {
    const absl::Status error = EglFailure("EGL context");
    impl_->Close();
    return error;
  }
  if (!eglMakeCurrent(impl_->display, impl_->surface, impl_->surface,
                      impl_->context)) {
    const absl::Status error = EglFailure("EGL current");
    impl_->Close();
    return error;
  }
  impl_->current = true;
  impl_->config = config;
  impl_->native_window = native_window;
  return absl::OkStatus();
}

absl::Status GlesWindowContext::RefreshSurface() {
  if (!is_open() || impl_->config == 0 || impl_->native_window == nullptr) {
    return absl::FailedPreconditionError("EGL window is closed");
  }
  if (!eglMakeCurrent(impl_->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                      EGL_NO_CONTEXT)) {
    return EglFailure("EGL detach before window resize");
  }
  impl_->current = false;
  if (impl_->surface != EGL_NO_SURFACE) {
    eglDestroySurface(impl_->display, impl_->surface);
    impl_->surface = EGL_NO_SURFACE;
  }
  impl_->surface = eglCreateWindowSurface(impl_->display, impl_->config,
                                          impl_->native_window, nullptr);
  if (impl_->surface == EGL_NO_SURFACE) {
    return EglFailure("EGL recreate resized window surface");
  }
  if (!eglMakeCurrent(impl_->display, impl_->surface, impl_->surface,
                      impl_->context)) {
    return EglFailure("EGL current after window resize");
  }
  impl_->current = true;
  return absl::OkStatus();
}

absl::StatusOr<WindowSize> GlesWindowContext::SurfaceSize() const {
  if (!is_open() || impl_->surface == EGL_NO_SURFACE) {
    return absl::FailedPreconditionError("EGL surface is closed");
  }
  EGLint width = 0;
  EGLint height = 0;
  if (!eglQuerySurface(impl_->display, impl_->surface, EGL_WIDTH, &width) ||
      !eglQuerySurface(impl_->display, impl_->surface, EGL_HEIGHT, &height) ||
      width <= 0 || height <= 0) {
    return EglFailure("EGL surface size");
  }
  return WindowSize{.width = width, .height = height};
}

absl::Status GlesWindowContext::MakeCurrent() {
  if (!is_open()) {
    return absl::FailedPreconditionError("EGL context is closed");
  }
  if (!eglMakeCurrent(impl_->display, impl_->surface, impl_->surface,
                      impl_->context)) {
    return absl::UnavailableError("EGL make-current failed");
  }
  impl_->current = true;
  return absl::OkStatus();
}

absl::Status GlesWindowContext::ClearCurrent() {
  if (!is_open()) {
    return absl::FailedPreconditionError("EGL context is closed");
  }
  if (!eglMakeCurrent(impl_->display, EGL_NO_SURFACE, EGL_NO_SURFACE,
                      EGL_NO_CONTEXT)) {
    return absl::UnavailableError("EGL clear-current failed");
  }
  impl_->current = false;
  return absl::OkStatus();
}

absl::Status GlesWindowContext::Swap() {
  if (!is_open()) {
    return absl::FailedPreconditionError("EGL context is closed");
  }
  const std::uint32_t before = impl_->measure_frames ? User::NTickCount() : 0;
  if (!eglSwapBuffers(impl_->display, impl_->surface)) {
    return absl::UnavailableError("EGL swap failed");
  }
  if (impl_->measure_frames) {
    const std::uint32_t elapsed = User::NTickCount() - before;
    ++impl_->metrics.frames;
    impl_->metrics.total_native_ticks += elapsed;
    if (elapsed > impl_->metrics.max_native_ticks) {
      impl_->metrics.max_native_ticks = elapsed;
    }
  }
  return absl::OkStatus();
}

absl::Status GlesWindowContext::SetSwapInterval(int interval) {
  if (!is_open()) {
    return absl::FailedPreconditionError("EGL context is closed");
  }
  if (interval < 0) {
    return absl::InvalidArgumentError("negative swap interval unsupported");
  }
  if (!eglSwapInterval(impl_->display, interval)) {
    return absl::UnavailableError("EGL swap interval unavailable");
  }
  impl_->swap_interval = interval;
  return absl::OkStatus();
}

int GlesWindowContext::swap_interval() const {
  return impl_ == nullptr ? 0 : impl_->swap_interval;
}

bool GlesWindowContext::is_open() const {
  return impl_ != nullptr && impl_->context != EGL_NO_CONTEXT;
}

void GlesWindowContext::set_measure_frames(bool enabled) {
  if (impl_ != nullptr) {
    impl_->measure_frames = enabled;
  }
}

GlesFrameMetrics GlesWindowContext::frame_metrics() const {
  return impl_ == nullptr ? GlesFrameMetrics{} : impl_->metrics;
}

void GlesWindowContext::Close() {
  if (impl_ != nullptr) {
    impl_->Close();
  }
}

namespace {

using Core = GlesWindowContext::Procedure;

struct CoreProcedure {
  std::string_view name;
  Core procedure;
};

// Symbian's eglGetProcAddress returns extensions only. Loaders such as glad
// and SDL_GL_GetProcAddress also request the statically exported core API.
// Sorted by name for binary search.
const CoreProcedure kCoreProcedures[] = {
    {"glActiveTexture", reinterpret_cast<Core>(&glActiveTexture)},
    {"glAttachShader", reinterpret_cast<Core>(&glAttachShader)},
    {"glBindAttribLocation", reinterpret_cast<Core>(&glBindAttribLocation)},
    {"glBindBuffer", reinterpret_cast<Core>(&glBindBuffer)},
    {"glBindFramebuffer", reinterpret_cast<Core>(&glBindFramebuffer)},
    {"glBindRenderbuffer", reinterpret_cast<Core>(&glBindRenderbuffer)},
    {"glBindTexture", reinterpret_cast<Core>(&glBindTexture)},
    {"glBlendColor", reinterpret_cast<Core>(&glBlendColor)},
    {"glBlendEquation", reinterpret_cast<Core>(&glBlendEquation)},
    {"glBlendEquationSeparate", reinterpret_cast<Core>(&glBlendEquationSeparate)},
    {"glBlendFunc", reinterpret_cast<Core>(&glBlendFunc)},
    {"glBlendFuncSeparate", reinterpret_cast<Core>(&glBlendFuncSeparate)},
    {"glBufferData", reinterpret_cast<Core>(&glBufferData)},
    {"glBufferSubData", reinterpret_cast<Core>(&glBufferSubData)},
    {"glCheckFramebufferStatus", reinterpret_cast<Core>(&glCheckFramebufferStatus)},
    {"glClear", reinterpret_cast<Core>(&glClear)},
    {"glClearColor", reinterpret_cast<Core>(&glClearColor)},
    {"glClearDepthf", reinterpret_cast<Core>(&glClearDepthf)},
    {"glClearStencil", reinterpret_cast<Core>(&glClearStencil)},
    {"glColorMask", reinterpret_cast<Core>(&glColorMask)},
    {"glCompileShader", reinterpret_cast<Core>(&glCompileShader)},
    {"glCompressedTexImage2D", reinterpret_cast<Core>(&glCompressedTexImage2D)},
    {"glCompressedTexSubImage2D", reinterpret_cast<Core>(&glCompressedTexSubImage2D)},
    {"glCopyTexImage2D", reinterpret_cast<Core>(&glCopyTexImage2D)},
    {"glCopyTexSubImage2D", reinterpret_cast<Core>(&glCopyTexSubImage2D)},
    {"glCreateProgram", reinterpret_cast<Core>(&glCreateProgram)},
    {"glCreateShader", reinterpret_cast<Core>(&glCreateShader)},
    {"glCullFace", reinterpret_cast<Core>(&glCullFace)},
    {"glDeleteBuffers", reinterpret_cast<Core>(&glDeleteBuffers)},
    {"glDeleteFramebuffers", reinterpret_cast<Core>(&glDeleteFramebuffers)},
    {"glDeleteProgram", reinterpret_cast<Core>(&glDeleteProgram)},
    {"glDeleteRenderbuffers", reinterpret_cast<Core>(&glDeleteRenderbuffers)},
    {"glDeleteShader", reinterpret_cast<Core>(&glDeleteShader)},
    {"glDeleteTextures", reinterpret_cast<Core>(&glDeleteTextures)},
    {"glDepthFunc", reinterpret_cast<Core>(&glDepthFunc)},
    {"glDepthMask", reinterpret_cast<Core>(&glDepthMask)},
    {"glDepthRangef", reinterpret_cast<Core>(&glDepthRangef)},
    {"glDetachShader", reinterpret_cast<Core>(&glDetachShader)},
    {"glDisable", reinterpret_cast<Core>(&glDisable)},
    {"glDisableVertexAttribArray", reinterpret_cast<Core>(&glDisableVertexAttribArray)},
    {"glDrawArrays", reinterpret_cast<Core>(&glDrawArrays)},
    {"glDrawElements", reinterpret_cast<Core>(&glDrawElements)},
    {"glEnable", reinterpret_cast<Core>(&glEnable)},
    {"glEnableVertexAttribArray", reinterpret_cast<Core>(&glEnableVertexAttribArray)},
    {"glFinish", reinterpret_cast<Core>(&glFinish)},
    {"glFlush", reinterpret_cast<Core>(&glFlush)},
    {"glFramebufferRenderbuffer", reinterpret_cast<Core>(&glFramebufferRenderbuffer)},
    {"glFramebufferTexture2D", reinterpret_cast<Core>(&glFramebufferTexture2D)},
    {"glFrontFace", reinterpret_cast<Core>(&glFrontFace)},
    {"glGenBuffers", reinterpret_cast<Core>(&glGenBuffers)},
    {"glGenFramebuffers", reinterpret_cast<Core>(&glGenFramebuffers)},
    {"glGenRenderbuffers", reinterpret_cast<Core>(&glGenRenderbuffers)},
    {"glGenTextures", reinterpret_cast<Core>(&glGenTextures)},
    {"glGenerateMipmap", reinterpret_cast<Core>(&glGenerateMipmap)},
    {"glGetActiveAttrib", reinterpret_cast<Core>(&glGetActiveAttrib)},
    {"glGetActiveUniform", reinterpret_cast<Core>(&glGetActiveUniform)},
    {"glGetAttachedShaders", reinterpret_cast<Core>(&glGetAttachedShaders)},
    {"glGetAttribLocation", reinterpret_cast<Core>(&glGetAttribLocation)},
    {"glGetBooleanv", reinterpret_cast<Core>(&glGetBooleanv)},
    {"glGetBufferParameteriv", reinterpret_cast<Core>(&glGetBufferParameteriv)},
    {"glGetError", reinterpret_cast<Core>(&glGetError)},
    {"glGetFloatv", reinterpret_cast<Core>(&glGetFloatv)},
    {"glGetFramebufferAttachmentParameteriv", reinterpret_cast<Core>(&glGetFramebufferAttachmentParameteriv)},
    {"glGetIntegerv", reinterpret_cast<Core>(&glGetIntegerv)},
    {"glGetProgramInfoLog", reinterpret_cast<Core>(&glGetProgramInfoLog)},
    {"glGetProgramiv", reinterpret_cast<Core>(&glGetProgramiv)},
    {"glGetRenderbufferParameteriv", reinterpret_cast<Core>(&glGetRenderbufferParameteriv)},
    {"glGetShaderInfoLog", reinterpret_cast<Core>(&glGetShaderInfoLog)},
    {"glGetShaderPrecisionFormat", reinterpret_cast<Core>(&glGetShaderPrecisionFormat)},
    {"glGetShaderSource", reinterpret_cast<Core>(&glGetShaderSource)},
    {"glGetShaderiv", reinterpret_cast<Core>(&glGetShaderiv)},
    {"glGetString", reinterpret_cast<Core>(&glGetString)},
    {"glGetTexParameterfv", reinterpret_cast<Core>(&glGetTexParameterfv)},
    {"glGetTexParameteriv", reinterpret_cast<Core>(&glGetTexParameteriv)},
    {"glGetUniformLocation", reinterpret_cast<Core>(&glGetUniformLocation)},
    {"glGetUniformfv", reinterpret_cast<Core>(&glGetUniformfv)},
    {"glGetUniformiv", reinterpret_cast<Core>(&glGetUniformiv)},
    {"glGetVertexAttribPointerv", reinterpret_cast<Core>(&glGetVertexAttribPointerv)},
    {"glGetVertexAttribfv", reinterpret_cast<Core>(&glGetVertexAttribfv)},
    {"glGetVertexAttribiv", reinterpret_cast<Core>(&glGetVertexAttribiv)},
    {"glHint", reinterpret_cast<Core>(&glHint)},
    {"glIsBuffer", reinterpret_cast<Core>(&glIsBuffer)},
    {"glIsEnabled", reinterpret_cast<Core>(&glIsEnabled)},
    {"glIsFramebuffer", reinterpret_cast<Core>(&glIsFramebuffer)},
    {"glIsProgram", reinterpret_cast<Core>(&glIsProgram)},
    {"glIsRenderbuffer", reinterpret_cast<Core>(&glIsRenderbuffer)},
    {"glIsShader", reinterpret_cast<Core>(&glIsShader)},
    {"glIsTexture", reinterpret_cast<Core>(&glIsTexture)},
    {"glLineWidth", reinterpret_cast<Core>(&glLineWidth)},
    {"glLinkProgram", reinterpret_cast<Core>(&glLinkProgram)},
    {"glPixelStorei", reinterpret_cast<Core>(&glPixelStorei)},
    {"glPolygonOffset", reinterpret_cast<Core>(&glPolygonOffset)},
    {"glReadPixels", reinterpret_cast<Core>(&glReadPixels)},
    {"glReleaseShaderCompiler", reinterpret_cast<Core>(&glReleaseShaderCompiler)},
    {"glRenderbufferStorage", reinterpret_cast<Core>(&glRenderbufferStorage)},
    {"glSampleCoverage", reinterpret_cast<Core>(&glSampleCoverage)},
    {"glScissor", reinterpret_cast<Core>(&glScissor)},
    {"glShaderBinary", reinterpret_cast<Core>(&glShaderBinary)},
    {"glShaderSource", reinterpret_cast<Core>(&glShaderSource)},
    {"glStencilFunc", reinterpret_cast<Core>(&glStencilFunc)},
    {"glStencilFuncSeparate", reinterpret_cast<Core>(&glStencilFuncSeparate)},
    {"glStencilMask", reinterpret_cast<Core>(&glStencilMask)},
    {"glStencilMaskSeparate", reinterpret_cast<Core>(&glStencilMaskSeparate)},
    {"glStencilOp", reinterpret_cast<Core>(&glStencilOp)},
    {"glStencilOpSeparate", reinterpret_cast<Core>(&glStencilOpSeparate)},
    {"glTexImage2D", reinterpret_cast<Core>(&glTexImage2D)},
    {"glTexParameterf", reinterpret_cast<Core>(&glTexParameterf)},
    {"glTexParameterfv", reinterpret_cast<Core>(&glTexParameterfv)},
    {"glTexParameteri", reinterpret_cast<Core>(&glTexParameteri)},
    {"glTexParameteriv", reinterpret_cast<Core>(&glTexParameteriv)},
    {"glTexSubImage2D", reinterpret_cast<Core>(&glTexSubImage2D)},
    {"glUniform1f", reinterpret_cast<Core>(&glUniform1f)},
    {"glUniform1fv", reinterpret_cast<Core>(&glUniform1fv)},
    {"glUniform1i", reinterpret_cast<Core>(&glUniform1i)},
    {"glUniform1iv", reinterpret_cast<Core>(&glUniform1iv)},
    {"glUniform2f", reinterpret_cast<Core>(&glUniform2f)},
    {"glUniform2fv", reinterpret_cast<Core>(&glUniform2fv)},
    {"glUniform2i", reinterpret_cast<Core>(&glUniform2i)},
    {"glUniform2iv", reinterpret_cast<Core>(&glUniform2iv)},
    {"glUniform3f", reinterpret_cast<Core>(&glUniform3f)},
    {"glUniform3fv", reinterpret_cast<Core>(&glUniform3fv)},
    {"glUniform3i", reinterpret_cast<Core>(&glUniform3i)},
    {"glUniform3iv", reinterpret_cast<Core>(&glUniform3iv)},
    {"glUniform4f", reinterpret_cast<Core>(&glUniform4f)},
    {"glUniform4fv", reinterpret_cast<Core>(&glUniform4fv)},
    {"glUniform4i", reinterpret_cast<Core>(&glUniform4i)},
    {"glUniform4iv", reinterpret_cast<Core>(&glUniform4iv)},
    {"glUniformMatrix2fv", reinterpret_cast<Core>(&glUniformMatrix2fv)},
    {"glUniformMatrix3fv", reinterpret_cast<Core>(&glUniformMatrix3fv)},
    {"glUniformMatrix4fv", reinterpret_cast<Core>(&glUniformMatrix4fv)},
    {"glUseProgram", reinterpret_cast<Core>(&glUseProgram)},
    {"glValidateProgram", reinterpret_cast<Core>(&glValidateProgram)},
    {"glVertexAttrib1f", reinterpret_cast<Core>(&glVertexAttrib1f)},
    {"glVertexAttrib1fv", reinterpret_cast<Core>(&glVertexAttrib1fv)},
    {"glVertexAttrib2f", reinterpret_cast<Core>(&glVertexAttrib2f)},
    {"glVertexAttrib2fv", reinterpret_cast<Core>(&glVertexAttrib2fv)},
    {"glVertexAttrib3f", reinterpret_cast<Core>(&glVertexAttrib3f)},
    {"glVertexAttrib3fv", reinterpret_cast<Core>(&glVertexAttrib3fv)},
    {"glVertexAttrib4f", reinterpret_cast<Core>(&glVertexAttrib4f)},
    {"glVertexAttrib4fv", reinterpret_cast<Core>(&glVertexAttrib4fv)},
    {"glVertexAttribPointer", reinterpret_cast<Core>(&glVertexAttribPointer)},
    {"glViewport", reinterpret_cast<Core>(&glViewport)},
};

}  // namespace

GlesWindowContext::Procedure absl_nullable GlesWindowContext::GetProcAddress(
    std::string_view name) {
  if (name.empty() || name.size() >= 128) {
    return nullptr;
  }
  const auto* absl_nonnull end = std::end(kCoreProcedures);
  const auto* absl_nonnull found = std::lower_bound(
      std::begin(kCoreProcedures), end, name,
      [](const CoreProcedure& entry, std::string_view key) {
        return entry.name < key;
      });
  if (found != end && found->name == name) {
    return found->procedure;
  }
  char terminated[128];
  std::memcpy(terminated, name.data(), name.size());
  terminated[name.size()] = '\0';
  return eglGetProcAddress(terminated);
}

}  // namespace symbian::api::display
