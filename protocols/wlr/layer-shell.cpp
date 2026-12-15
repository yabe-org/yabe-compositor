#include "layer-shell.hpp"

#include <wayland-server-core.h>
#include <wayland-server.h>
#include <wlr-layer-shell-protocol.h>

#include "core/layer-manager.hpp"
#include "core/server.hpp"
#include "core/surface.hpp"
#include "layer-surface.hpp"

namespace yabe::proto::wlr::layer_shell {
namespace {
constexpr struct zwlr_layer_shell_v1_interface kImpl = {
    .get_layer_surface =
        [](wl_client* client, wl_resource* resource, uint32_t id,
            wl_resource* surface_resource, wl_resource* /*output_resource*/,
            uint32_t layer_enum, const char* name_space) {
          auto wl_surface = core::server::get().resources.get<core::Surface>(
              surface_resource);
          core::Layer layer = core::Layer::UNSPECIFIED;
          switch (layer_enum) {
            case ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND:
              layer = core::Layer::BACKGROUND;
              break;
            case ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM:
              layer = core::Layer::BOTTOM;
              break;
            case ZWLR_LAYER_SHELL_V1_LAYER_TOP:
              layer = core::Layer::TOP;
              break;
            case ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY:
              layer = core::Layer::OVERLAY;
              break;
            default:
              wl_resource_post_error(resource,
                  ZWLR_LAYER_SHELL_V1_ERROR_INVALID_LAYER, "invalid enum");
              return;
          }
          layer_surface::create(client, wl_resource_get_version(resource), id,
              wl_surface, name_space, layer);
        },
    .destroy =
        [](wl_client* /*client*/, wl_resource* resource) {
          wl_resource_destroy(resource);
        },
};
}  // namespace

void bind(wl_client* client, void* /*data*/, uint32_t version, uint32_t id) {
  wl_resource* resource = wl_resource_create(
      client, &zwlr_layer_shell_v1_interface, static_cast<int>(version), id);
  if (resource == nullptr) {
    wl_client_post_no_memory(client);
    return;
  }
  wl_resource_set_implementation(resource, &kImpl, nullptr, nullptr);
}
}  // namespace yabe::proto::wlr::layer_shell
