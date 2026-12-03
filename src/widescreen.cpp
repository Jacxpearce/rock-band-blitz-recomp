// rbb - ultrawide displays (see widescreen.h).
//
// The game renders a 1280x720 frame. On a wider screen the frame is stretched over it (the Xenos path's presenter
// with present_letterbox = false; NativeXRenderer renders at the screen's aspect ratio itself when
// native_x_renderer_fill_screen is on and the profile says the cameras are widened), and the game's cameras are
// widened by the same factor, the screen's aspect ratio over 16:9: they see more at the sides and keep their vertical
// field of view, and the culling follows, as the frustum is built from the same number.
//
// The cameras are Milo's RndCam, as in Rock Band 2 (RB2Recomp's src/widescreen.cpp, MIT, Gustavo Garcia, which
// this follows). sub_821FF728 updates a camera's projection: f31 = [cam+740] / [cam+736] (its screen rectangle's
// height over width) times [cam+716], times its target texture's height over width ([cam+756], the texture's ints at
// +92 and +88) or TheRnd's ratio (its virtual at +204, 0.5625 at 1280x720). At 0x821FF7AC it builds the frustum
// (sub_8231F428 with near [cam+704], far [cam+708], the vertical field of view [cam+712] and f31) and the projection.
// A vertical field of view of 0 is a parallel projection (2D), left alone, as are the cameras that render to a
// texture (their own aspect ratio).
//
// Vert+: on a screen taller than 16:9 (16:10, 4:3) the cameras keep their horizontal view and see more at the top and
// bottom instead. The vertical field of view [cam+712] feeds the frustum (sub_8231F428's f3) and the projection
// (read again after it): the hook at 0x821FF7AC writes a taller one there, and the hook at 0x821FF8BC, where
// both of the projection's paths meet, puts the camera's own back before anything else reads it. The game turns
// the field of view into a tangent with tan(fov * [0x8200D918]); the taller one is atan(tan(fov * k) / factor) / k,
// whatever the unit.

#include "widescreen.h"

#include <native_x_renderer/native_x_renderer.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/ppc/context.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>

#include <atomic>
#include <cmath>
#include <cstring>

#include "project.h"

REXCVAR_DEFINE_BOOL(rbb_ultrawide, false, "RBB",
                    "Ultrawide on the Xenos path: the game's 3D cameras see as much more at the sides as the window "
                    "is wider than 16:9 (the presenter then stretches the 1280x720 image: present_letterbox = false, "
                    "which src/options.cpp sets). With NativeXRenderer, native_x_renderer_fill_screen does this");

namespace {

constexpr double kGuestAspect = 16.0 / 9.0;

std::atomic<double> g_aspect_factor{1.0};

// RndCam fields (sub_821FF728).
constexpr uint32_t kCamYFov = 712;
constexpr uint32_t kCamTargetTexture = 756;
// The factor the game multiplies the field of view by before its tangent (sub_821FF728 and sub_8231F428).
constexpr uint32_t kFovToTangentAngle = 0x8200D918;

// Vert+: the camera whose field of view the first hook made taller, and its own, for the second hook.
thread_local uint32_t t_taller_camera = 0;
thread_local uint32_t t_own_fov_bits = 0;

uint8_t* GuestBase() {
  auto* kernel = rex::system::kernel_state();
  return kernel && kernel->memory() ? kernel->memory()->virtual_membase() : nullptr;
}

void StoreWord(uint8_t* base, uint32_t address, uint32_t value) {
  value = __builtin_bswap32(value);
  std::memcpy(base + address, &value, 4);
}

uint32_t LoadWord(const uint8_t* base, uint32_t address) {
  uint32_t value;
  std::memcpy(&value, base + address, 4);
  return __builtin_bswap32(value);
}

float LoadFloat(const uint8_t* base, uint32_t address) {
  uint32_t bits = LoadWord(base, address);
  float value;
  std::memcpy(&value, &bits, 4);
  return value;
}

}  // namespace

namespace rbb {

void SetOutputSize(uint32_t width, uint32_t height) {
  double factor = 1.0;
  if (native_x_renderer::Renders()) {
    // NativeXRenderer renders at the output's aspect ratio when it fills it: follow its factor. A wider output
    // widens the cameras (Hor+), a taller one makes them taller (Vert+).
    const double native = native_x_renderer::AspectFactor();
    if (native > 0.0) factor = native;
  } else if (REXCVAR_GET(rbb_ultrawide) && width > 0 && height > 0) {
    factor = (double(width) / double(height)) / kGuestAspect;
  }
  if (std::abs(factor - 1.0) < 0.005) factor = 1.0;
  if (g_aspect_factor.exchange(factor) != factor) {
    if (factor >= 1.0) {
      REXLOG_INFO("[ultrawide] output {}x{}: cameras widened by {:.4f} (Hor+)", width, height, factor);
    } else {
      REXLOG_INFO("[ultrawide] output {}x{}: cameras made taller by {:.4f} (Vert+)", width, height, 1.0 / factor);
    }
  }
}

double AspectFactor() { return g_aspect_factor.load(std::memory_order_relaxed); }

}  // namespace rbb

// 0x821FF7AC (sub_821FF728, RndCam's projection update): r31 the camera, f31 its view's height over width.
void RBBCameraAspectHook(PPCRegister& r31, PPCRegister& f31) {
  t_taller_camera = 0;
  const double factor = g_aspect_factor.load(std::memory_order_relaxed);
  if (factor == 1.0) return;
  uint8_t* base = GuestBase();
  if (!base) return;
  const uint32_t camera = r31.u32;
  if (LoadWord(base, camera + kCamTargetTexture) != 0) return;  // renders to a texture: its own aspect ratio
  const float fov = LoadFloat(base, camera + kCamYFov);
  if (fov == 0.0f) return;                                       // a parallel projection (2D)
  // The view's height over its width: smaller for a wider screen (Hor+), larger for a taller one.
  f31.f64 /= factor;
  if (factor > 1.0) return;
  // Vert+: the horizontal view kept, so a taller vertical one.
  const double k = LoadFloat(base, kFovToTangentAngle);
  const double tangent = std::tan(double(fov) * k);
  if (k == 0.0 || !std::isfinite(tangent) || tangent <= 0.0) return;
  const float taller = float(std::atan(tangent / factor) / k);
  uint32_t bits;
  std::memcpy(&bits, &taller, 4);
  t_own_fov_bits = LoadWord(base, camera + kCamYFov);
  t_taller_camera = camera;
  StoreWord(base, camera + kCamYFov, bits);
}

// 0x821FF8BC (sub_821FF728, both of the projection's paths met): the camera's own vertical field of view back.
void RBBCameraAspectRestoreHook(PPCRegister& r31) {
  if (t_taller_camera == 0) return;
  if (t_taller_camera == r31.u32) {
    if (uint8_t* base = GuestBase()) StoreWord(base, t_taller_camera + kCamYFov, t_own_fov_bits);
  }
  t_taller_camera = 0;
}
