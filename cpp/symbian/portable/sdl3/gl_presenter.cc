// Copyright 2026 The Symbian SDK Authors.
// Licensed under the Apache License, Version 2.0.

#include "gl_presenter.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <absl/base/nullability.h>

namespace symbian::sdl3 {
namespace {

// Framebuffer the app selects by binding 0, and the app's last binding.
GLuint redirected_default = 0;
GLuint app_binding = 0;

constexpr GLuint kPositionAttribute = 0;
constexpr GLuint kSecondAttribute = 1;

constexpr char kColorVertex[] =
    "attribute vec2 a_position;\n"
    "attribute vec4 a_color;\n"
    "uniform vec2 u_scale;\n"
    "varying vec4 v_color;\n"
    "void main() {\n"
    "  v_color = a_color;\n"
    "  gl_Position = vec4(a_position.x * u_scale.x - 1.0,\n"
    "                     1.0 - a_position.y * u_scale.y, 0.0, 1.0);\n"
    "}\n";
constexpr char kColorFragment[] =
    "precision mediump float;\n"
    "varying vec4 v_color;\n"
    "void main() { gl_FragColor = v_color; }\n";
constexpr char kBlitVertex[] =
    "attribute vec2 a_position;\n"
    "attribute vec2 a_uv;\n"
    "varying vec2 v_uv;\n"
    "void main() {\n"
    "  v_uv = a_uv;\n"
    "  gl_Position = vec4(a_position, 0.0, 1.0);\n"
    "}\n";
constexpr char kBlitFragment[] =
    "precision mediump float;\n"
    "uniform sampler2D u_frame;\n"
    "varying vec2 v_uv;\n"
    "void main() { gl_FragColor = texture2D(u_frame, v_uv); }\n";

GLuint CompileShader(GLenum type, const char* absl_nonnull source) {
  const GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint compiled = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
  if (compiled != GL_TRUE) {
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

GLuint LinkProgram(const char* absl_nonnull vertex_source, const char* absl_nonnull fragment_source,
                   const char* absl_nonnull second_attribute) {
  const GLuint vertex = CompileShader(GL_VERTEX_SHADER, vertex_source);
  const GLuint fragment = CompileShader(GL_FRAGMENT_SHADER, fragment_source);
  GLuint program = 0;
  if (vertex != 0 && fragment != 0) {
    program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glBindAttribLocation(program, kPositionAttribute, "a_position");
    glBindAttribLocation(program, kSecondAttribute, second_attribute);
    glLinkProgram(program);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
      glDeleteProgram(program);
      program = 0;
    }
  }
  if (vertex != 0) {
    glDeleteShader(vertex);
  }
  if (fragment != 0) {
    glDeleteShader(fragment);
  }
  return program;
}

struct AttributeState {
  GLint enabled = 0;
  GLint size = 4;
  GLint type = GL_FLOAT;
  GLint normalized = 0;
  GLint stride = 0;
  GLint buffer = 0;
  void* absl_nullable pointer = nullptr;

  void Save(GLuint index) {
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_ARRAY_ENABLED, &enabled);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_ARRAY_SIZE, &size);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_ARRAY_TYPE, &type);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &normalized);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &stride);
    glGetVertexAttribiv(index, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buffer);
    glGetVertexAttribPointerv(index, GL_VERTEX_ATTRIB_ARRAY_POINTER, &pointer);
  }

  void Restore(GLuint index) const {
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(buffer));
    glVertexAttribPointer(index, size, static_cast<GLenum>(type),
                          normalized ? GL_TRUE : GL_FALSE, stride, pointer);
    if (enabled) {
      glEnableVertexAttribArray(index);
    } else {
      glDisableVertexAttribArray(index);
    }
  }
};

// Saves the GL state the presenter changes and restores it on destruction.
class StateGuard final {
 public:
  StateGuard() {
    glGetIntegerv(GL_CURRENT_PROGRAM, &program_);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_buffer_);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active_texture_);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture_);
    glGetIntegerv(GL_VIEWPORT, viewport_.data());
    glGetBooleanv(GL_COLOR_WRITEMASK, color_mask_.data());
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend_src_rgb_);
    glGetIntegerv(GL_BLEND_DST_RGB, &blend_dst_rgb_);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend_src_alpha_);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blend_dst_alpha_);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &blend_equation_rgb_);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blend_equation_alpha_);
    for (std::size_t index = 0; index < kCapabilities.size(); ++index) {
      enabled_[index] = glIsEnabled(kCapabilities[index]);
      glDisable(kCapabilities[index]);
    }
    position_.Save(kPositionAttribute);
    second_.Save(kSecondAttribute);
  }

  StateGuard(const StateGuard&) = delete;
  StateGuard& operator=(const StateGuard&) = delete;

  ~StateGuard() {
    position_.Restore(kPositionAttribute);
    second_.Restore(kSecondAttribute);
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_buffer_));
    for (std::size_t index = 0; index < kCapabilities.size(); ++index) {
      if (enabled_[index]) {
        glEnable(kCapabilities[index]);
      }
    }
    glBlendEquationSeparate(static_cast<GLenum>(blend_equation_rgb_),
                            static_cast<GLenum>(blend_equation_alpha_));
    glBlendFuncSeparate(static_cast<GLenum>(blend_src_rgb_),
                        static_cast<GLenum>(blend_dst_rgb_),
                        static_cast<GLenum>(blend_src_alpha_),
                        static_cast<GLenum>(blend_dst_alpha_));
    glViewport(viewport_[0], viewport_[1], viewport_[2], viewport_[3]);
    glColorMask(color_mask_[0], color_mask_[1], color_mask_[2], color_mask_[3]);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_));
    glActiveTexture(static_cast<GLenum>(active_texture_));
    glUseProgram(static_cast<GLuint>(program_));
  }

 private:
  static constexpr std::array<GLenum, 5> kCapabilities = {
      GL_BLEND, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_DEPTH_TEST, GL_CULL_FACE};

  GLint program_ = 0;
  GLint array_buffer_ = 0;
  GLint active_texture_ = GL_TEXTURE0;
  GLint texture_ = 0;
  std::array<GLint, 4> viewport_{};
  std::array<GLboolean, 4> color_mask_{GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
  GLint blend_src_rgb_ = GL_ONE;
  GLint blend_dst_rgb_ = GL_ZERO;
  GLint blend_src_alpha_ = GL_ONE;
  GLint blend_dst_alpha_ = GL_ZERO;
  GLint blend_equation_rgb_ = GL_FUNC_ADD;
  GLint blend_equation_alpha_ = GL_FUNC_ADD;
  std::array<GLboolean, kCapabilities.size()> enabled_{};
  AttributeState position_;
  AttributeState second_;
};

struct ColorVertex {
  float x;
  float y;
  std::uint8_t rgba[4];
};

}  // namespace

void GL_APIENTRY GlPresenter::BindFramebuffer(GLenum target,
                                              GLuint framebuffer) {
  app_binding = framebuffer;
  glBindFramebuffer(target, framebuffer == 0 ? redirected_default : framebuffer);
}

void GlPresenter::Configure(int frame_width, int frame_height,
                            int surface_width, int surface_height) {
  frame_width_ = frame_width;
  frame_height_ = frame_height;
  surface_width_ = surface_width;
  surface_height_ = surface_height;
  const bool rotate = frame_width > frame_height &&
                      surface_height > surface_width &&
                      frame_width > 0 && frame_height > 0;
  if (rotate && framebuffer_ != 0 && allocated_width_ == frame_width &&
      allocated_height_ == frame_height) {
    return;
  }
  if (framebuffer_ != 0) {
    redirected_default = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, app_binding);
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteTextures(1, &texture_);
    framebuffer_ = 0;
    texture_ = 0;
  }
  if (!rotate) {
    return;
  }
  GLint previous_unit = GL_TEXTURE0;
  glGetIntegerv(GL_ACTIVE_TEXTURE, &previous_unit);
  glActiveTexture(GL_TEXTURE0);
  GLint previous_texture = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous_texture);
  glGenTextures(1, &texture_);
  glBindTexture(GL_TEXTURE_2D, texture_);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, frame_width, frame_height, 0, GL_RGB,
               GL_UNSIGNED_SHORT_5_6_5, nullptr);
  glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previous_texture));
  glActiveTexture(static_cast<GLenum>(previous_unit));
  glGenFramebuffers(1, &framebuffer_);
  glBindFramebuffer(GL_FRAMEBUFFER, framebuffer_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                         texture_, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
    glBindFramebuffer(GL_FRAMEBUFFER, app_binding);
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteTextures(1, &texture_);
    framebuffer_ = 0;
    texture_ = 0;
    return;
  }
  allocated_width_ = frame_width;
  allocated_height_ = frame_height;
  redirected_default = framebuffer_;
  glBindFramebuffer(GL_FRAMEBUFFER,
                    app_binding == 0 ? redirected_default : app_binding);
}

bool GlPresenter::EnsurePrograms() {
  if (color_program_ != 0 && blit_program_ != 0) {
    return true;
  }
  if (programs_failed_) {
    return false;
  }
  color_program_ = LinkProgram(kColorVertex, kColorFragment, "a_color");
  blit_program_ = LinkProgram(kBlitVertex, kBlitFragment, "a_uv");
  if (color_program_ == 0 || blit_program_ == 0) {
    programs_failed_ = true;
    return false;
  }
  color_scale_ = glGetUniformLocation(color_program_, "u_scale");
  glUseProgram(blit_program_);
  glUniform1i(glGetUniformLocation(blit_program_, "u_frame"), 0);
  return true;
}

void GlPresenter::DrawOverlay(std::span<const OverlayRect> overlay) {
  std::vector<ColorVertex> vertices;
  vertices.reserve(overlay.size() * 6);
  for (const OverlayRect& rect : overlay) {
    const std::uint8_t r = static_cast<std::uint8_t>(rect.rgba >> 24);
    const std::uint8_t g = static_cast<std::uint8_t>(rect.rgba >> 16);
    const std::uint8_t b = static_cast<std::uint8_t>(rect.rgba >> 8);
    const std::uint8_t a = static_cast<std::uint8_t>(rect.rgba);
    const float left = rect.x;
    const float top = rect.y;
    const float right = rect.x + rect.width;
    const float bottom = rect.y + rect.height;
    const ColorVertex corners[6] = {
        {left, top, {r, g, b, a}},     {right, top, {r, g, b, a}},
        {left, bottom, {r, g, b, a}},  {left, bottom, {r, g, b, a}},
        {right, top, {r, g, b, a}},    {right, bottom, {r, g, b, a}},
    };
    vertices.insert(vertices.end(), std::begin(corners), std::end(corners));
  }
  glBindFramebuffer(GL_FRAMEBUFFER, redirected_default);
  glViewport(0, 0, frame_width_, frame_height_);
  glUseProgram(color_program_);
  glUniform2f(color_scale_, 2.0F / static_cast<float>(frame_width_),
              2.0F / static_cast<float>(frame_height_));
  glEnable(GL_BLEND);
  glBlendEquation(GL_FUNC_ADD);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glVertexAttribPointer(kPositionAttribute, 2, GL_FLOAT, GL_FALSE,
                        sizeof(ColorVertex), &vertices[0].x);
  glVertexAttribPointer(kSecondAttribute, 4, GL_UNSIGNED_BYTE, GL_TRUE,
                        sizeof(ColorVertex), &vertices[0].rgba[0]);
  glEnableVertexAttribArray(kPositionAttribute);
  glEnableVertexAttribArray(kSecondAttribute);
  glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
  glDisable(GL_BLEND);
}

void GlPresenter::DrawRotatedFrame() {
  // The frame's top-left corner appears at the portrait surface's top-right,
  // matching a device turned clockwise into landscape.
  static constexpr float kQuad[] = {
      -1.0F, -1.0F, 1.0F, 0.0F,  //
      1.0F,  -1.0F, 1.0F, 1.0F,  //
      -1.0F, 1.0F,  0.0F, 0.0F,  //
      1.0F,  1.0F,  0.0F, 1.0F,
  };
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, surface_width_, surface_height_);
  glUseProgram(blit_program_);
  glBindTexture(GL_TEXTURE_2D, texture_);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glVertexAttribPointer(kPositionAttribute, 2, GL_FLOAT, GL_FALSE,
                        4 * sizeof(float), &kQuad[0]);
  glVertexAttribPointer(kSecondAttribute, 2, GL_FLOAT, GL_FALSE,
                        4 * sizeof(float), &kQuad[2]);
  glEnableVertexAttribArray(kPositionAttribute);
  glEnableVertexAttribArray(kSecondAttribute);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void GlPresenter::BeforeSwap(std::span<const OverlayRect> overlay) {
  if ((overlay.empty() && framebuffer_ == 0) || frame_width_ <= 0 ||
      frame_height_ <= 0) {
    return;
  }
  // Construct the guard first: preparing the programs changes the current one.
  StateGuard guard;
  if (!EnsurePrograms()) {
    return;
  }
  if (!overlay.empty()) {
    DrawOverlay(overlay);
  }
  if (framebuffer_ != 0) {
    DrawRotatedFrame();
  } else {
    glBindFramebuffer(GL_FRAMEBUFFER, app_binding);
  }
}

void GlPresenter::AfterSwap() {
  if (framebuffer_ != 0) {
    glBindFramebuffer(GL_FRAMEBUFFER,
                      app_binding == 0 ? redirected_default : app_binding);
  }
}

void GlPresenter::Release() {
  if (framebuffer_ != 0) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &framebuffer_);
    glDeleteTextures(1, &texture_);
  }
  if (color_program_ != 0) {
    glDeleteProgram(color_program_);
  }
  if (blit_program_ != 0) {
    glDeleteProgram(blit_program_);
  }
  Abandon();
}

void GlPresenter::Abandon() {
  framebuffer_ = 0;
  texture_ = 0;
  color_program_ = 0;
  blit_program_ = 0;
  programs_failed_ = false;
  allocated_width_ = 0;
  allocated_height_ = 0;
  redirected_default = 0;
  app_binding = 0;
}

}  // namespace symbian::sdl3
