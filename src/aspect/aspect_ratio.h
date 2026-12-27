#pragma once

#include <cstdint>

namespace fuse::aspect
{
  // Once a frame, on the render thread (Swap): applies a changed request
  // (display_aspect changed, or the window changed shape with "auto").
  void Update(uint8_t *base, uint32_t device);

  // The scene camera's projection (sub_828888B0 / sub_82888158): horizontal
  // field of view in radians and width / height, both made for the requested
  // shape. Unchanged with display_aspect = "original".
  void WidenProjection(uint8_t *base, double &fov_x, double &aspect);

  // The engine's shader creation (sub_8288F858 pixel, sub_828901C8 vertex):
  // remembers which objects draw 2D made for 16:9.
  void OnCreateShader(uint8_t *base, bool pixel, uint32_t container, uint32_t object);

  // The bound shaders changed (GpuLoadShaders, SetVertexShader, SetPixelShader).
  void OnBindShaders(uint8_t *base, uint32_t device, uint32_t vertex_shader, uint32_t pixel_shader,
                     bool set_vertex, bool set_pixel);

  // The bound shaders draw 2D over the whole frame (not into a smaller texture).
  bool DrawsOverFrame(const uint8_t *base, uint32_t device);

  // The HUD movie (settings/scaleform/as2/hud_wide.as, about twice a second): whether one of
  // its full-screen layers shows, widened past the 16:9 part (low-health blood, sniper scope).
  // While one does, narrowed Scaleform draws are not clipped to that part, so they reach the
  // screen's sides; the report lapses after a second. Returns the 2D's width scale (1: none).
  float ReportWideLayers(bool shown);
} // namespace fuse::aspect
