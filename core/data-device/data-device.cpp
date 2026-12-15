#include "data-device.hpp"

#include <wayland-server-protocol.h>

#include <utility>

#include "core/server-seat/pointer-grab/drag-and-drop.hpp"
#include "core/server.hpp"

namespace yabe::core::data_device {
DataDevice::DataDevice(wl_resource* resource) : resource_(resource) {
}

void DataDevice::start_drag(std::optional<std::shared_ptr<DataSource>> source,
    std::optional<std::weak_ptr<Surface>> icon_surface) {
  std::weak_ptr<DataSource> drag_source;
  if (source.has_value()) {
    drag_source = source.value();
  }
  if (icon_surface.has_value()) {
    server::get().ray_cursor.set_drag_and_drop_icon(
        std::weak_ptr(*icon_surface));
  }

  core::server::get().seat.pointer.start_grab(
      core::server_seat::pointer_grab::DragAndDropPointerGrab::start(
          std::move(drag_source)));
}

void DataDevice::set_selection(std::shared_ptr<DataSource> source) {  // NOLINT
  server::get().seat.data_device.set_selection(std::move(source));
}
}  // namespace yabe::core::data_device
