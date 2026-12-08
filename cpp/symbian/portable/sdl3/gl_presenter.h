// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#ifndef SYMBIAN_PORTABLE_SDL3_GL_PRESENTER_H_
#define SYMBIAN_PORTABLE_SDL3_GL_PRESENTER_H_

#include <cstdint>
#include <span>

#include <GLES2/gl2.h>

namespace symbian::sdl3 {

// A filled rectangle in window coordinates, drawn over the app's frame.
struct OverlayRect {
  float x = 0;
  float y = 0;
  float width = 0;
  float height = 0;
  std::uint32_t rgba = 0;  // 0xRRGGBBAA
};

// Presents an app's GLES frame with SDK overlays. While a landscape app runs
// on a portrait EGL surface, the app renders into a landscape framebuffer that
// is rotated 90 degrees clockwise onto the surface at swap time.
//
// The app must reach glBindFramebuffer through SDL_GL_GetProcAddress, so that
// binding framebuffer 0 selects the landscape framebuffer while it exists.
// All methods run on the thread with the current GL context.
class GlPresenter final {
 public:
  GlPresenter() = default;
  GlPresenter(const GlPresenter&) = delete;
  GlPresenter& operator=(const GlPresenter&) = delete;

  // Updates the app frame and EGL surface sizes. Allocates or releases the
  // landscape framebuffer as needed.
  void Configure(int frame_width, int frame_height, int surface_width,
                 int surface_height);
  // Draws overlays and, when rotating, the frame onto the surface.
  void BeforeSwap(std::span<const OverlayRect> overlay);
  // Restores the app's framebuffer binding after eglSwapBuffers.
  void AfterSwap();
  // Deletes GL objects. The context must still be current.
  void Release();
  // Forgets GL objects after their context was destroyed.
  void Abandon();

  bool rotating() const { return framebuffer_ != 0; }

  // glBindFramebuffer replacement returned by SDL_GL_GetProcAddress.
  static void GL_APIENTRY BindFramebuffer(GLenum target, GLuint framebuffer);

 private:
  bool EnsurePrograms();
  void DrawOverlay(std::span<const OverlayRect> overlay);
  void DrawRotatedFrame();

  int frame_width_ = 0;
  int frame_height_ = 0;
  int surface_width_ = 0;
  int surface_height_ = 0;
  int allocated_width_ = 0;
  int allocated_height_ = 0;
  GLuint framebuffer_ = 0;
  GLuint texture_ = 0;
  GLuint color_program_ = 0;
  GLint color_scale_ = -1;
  GLuint blit_program_ = 0;
  bool programs_failed_ = false;
};

}  // namespace symbian::sdl3

#endif  // SYMBIAN_PORTABLE_SDL3_GL_PRESENTER_H_
