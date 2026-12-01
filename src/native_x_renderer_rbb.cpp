// Rock Band Blitz - NativeXRenderer: the game's D3D entry points and its D3D device and object layouts.
//
// default.xex links XDK 2.0.21076's Direct3D library at about 0x82508000-0x8252F000. No mapped game uses this
// XDK; the layout was read from the code (offline, from the generated C++ with NativeXRenderer's tools/):
//   - the draws' flush (sub_8251B638) gives the six dirty masks from +0, the fetch constants (+1152, flushed by
//     sub_82521660 from the low half of the +24 mask, slot 0 in bit 31), the float constants (+1920, +6016),
//     the bool/loop constants (+10112) and the register shadow groups: all of it as GH Metallica's (7978) and
//     Rock Band 2's (7645);
//   - the current objects block moved: RT0-3 at +12816 (SetRenderTarget, sub_8250B898, stores at
//     (index + 3204) * 4), the depth at +12832 (SetDepthStencilSurface, sub_8250BC28), the targets BeginTiling
//     saves at +13104-13120, the tile count at +13124 and the rects from +13128 (BeginTiling, sub_8251BD40);
//   - BeginVertices (sub_8251A7D8) and BeginIndexedVertices (sub_8251ACE0) keep the address of their last
//     packet dword at +13844, which EndVertices (sub_8251A7C8) and DrawVerticesUP (sub_8251AC98) copy into the
//     write pointer (+48);
//   - the resource objects are POTCAWE's / Rock Band 2's: a surface's RB_SURFACE_INFO at +24, its
//     RB_COLOR_INFO / RB_DEPTH_INFO at +28 (SetRenderTarget, SetDepthStencilSurface), its size at +36 (width - 1
//     in bits 18-31, height - 1 in bits 3-17: the surface header builder sub_82507F38, and ClearF reads it back);
//     a texture's fetch constant at +28 (Present copies the front buffer's 24 bytes from there).
// The trace (--native_x_renderer_trace) and the observer (--native_x_renderer_verify) check all of this at run
// time; see README-NXR.md. The hooks only run the original function unless a NativeXRenderer feature is on.

#include "native_x_renderer_rbb.h"

#include <native_x_renderer/hooks.h>

// Draws. The engine's draw submitters are at 0x823E9000-0x823F9000. DrawVerticesUP calls BeginVertices and
// commits its packets inline; EndVertices is that same store, called by the engine after its own
// BeginVertices / BeginIndexedVertices: inline_draw_end commits all of them (as in Rock Band 2), so EndVertices is
// not hooked.
NATIVE_X_RENDERER_HOOK(8251B638, DrawIndexedVertices)  // DRAW_INDX with DMA indices, 2 engine sites
NATIVE_X_RENDERER_HOOK(8251B220, DrawVertices)         // DRAW_INDX, auto indices, 1 engine site
NATIVE_X_RENDERER_HOOK(8251AC98, DrawVerticesUP)       // BeginVertices + memcpy + [dev+48] = [dev+13844]
NATIVE_X_RENDERER_HOOK(8251A7D8, BeginVertices)        // (dev, prim, count, stride): fetch constant 31 + DRAW_INDX
NATIVE_X_RENDERER_HOOK(8251ACE0, BeginIndexedVertices)

// Targets, clears, the resolve, tiling. The engine calls SetRenderTarget through 0x8250BF00 (b 0x8250B898).
NATIVE_X_RENDERER_HOOK(8250B898, SetRenderTarget)
NATIVE_X_RENDERER_HOOK(8250BC28, SetDepthStencilSurface)
NATIVE_X_RENDERER_HOOK(8251A708, Clear)   // D3DCOLOR to float4, then ClearF per rect
NATIVE_X_RENDERER_HOOK(8251A5D0, ClearF)  // (dev, flags, rect, float4*, Z, stencil); BeginTiling calls it too
NATIVE_X_RENDERER_HOOK(8250DA90, Resolve)  // the engine's 13 sites; it calls the worker sub_8250C938 (RB_COPY_*)
NATIVE_X_RENDERER_HOOK(8251BD40, BeginTiling)
NATIVE_X_RENDERER_HOOK(8251C0B0, EndTiling)

// Segments, queries, the frame. KickSegment returns the new write pointer (117 call sites, the library's
// reservations); it moves to the next segment through sub_8251F430. Present (D3DDevice_Swap: dev, front buffer,
// parameters) calls VdSwap; the engine's frame end sub_823F10D8 calls it.
NATIVE_X_RENDERER_HOOK(8251F770, KickSegment)
NATIVE_X_RENDERER_HOOK(8251F430, NewSegment)
NATIVE_X_RENDERER_HOOK(8250FF78, QueryIssue)    // (query, flags); the device at [query+0], tile count at +148
NATIVE_X_RENDERER_HOOK(82510228, QueryGetData)
NATIVE_X_RENDERER_HOOK(8251D580, Present)

namespace rbb {

const native_x_renderer::Profile& NativeXRendererProfile() {
  static const native_x_renderer::Profile profile = [] {
    native_x_renderer::Profile p;
    p.game = "Rock Band Blitz (5841122D)";
    p.xdk_version = "2.0.21076";
    p.output_width = 1280;
    p.output_height = 720;
    // src/widescreen.cpp widens the game's cameras by AspectFactor(): NativeXRenderer fills a window of any shape.
    p.widens_cameras = true;
    native_x_renderer::DeviceLayout& d = p.device;
    d.vs_constants_dirty = 0;
    d.ps_constants_dirty = 8;
    d.fetch_constants_dirty = 24;
    d.fetch_dirty_slot0_bit = 31;
    d.command_buffer_write = 48;
    d.fetch_constants = 1152;
    d.vs_float_constants = 1920;
    d.ps_float_constants = 6016;
    d.bool_loop_constants = 10112;
    d.register_groups = {{
        {10368, 0x2000, 16},
        {10444, 0x2100, 21},
        {10528, 0x2180, 5},
        {10548, 0x2200, 12},
        {10596, 0x2280, 21},
        {10680, 0x2300, 38},
        {10832, 0x2380, 8},
    }};
    d.flags = 11068;  // the tiling and predication flag bytes (+11068-11072)
    d.render_targets = 12816;
    d.depth_stencil = 12832;
    // The shaders the draws' program flush (sub_82522550) loads; which of the two is the vertex shader is not
    // confirmed (only the trace prints them).
    d.vertex_shader = 13068;
    d.pixel_shader = 13072;
    d.tile_count = 13124;
    d.tile_rects = 13128;
    d.inline_draw_end = 13844;
    native_x_renderer::ObjectLayout& o = p.objects;
    o.texture_fetch = 28;
    o.surface_info = 24;
    o.surface_color_depth_info = 28;
    o.surface_size = 36;
    o.surface_width_minus_one = {18, 14};
    o.surface_height_minus_one = {3, 15};
    o.buffer_address = 24;
    o.buffer_size = 28;
    return p;
  }();
  return profile;
}

}  // namespace rbb
