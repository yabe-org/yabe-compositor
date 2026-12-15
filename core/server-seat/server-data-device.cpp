#include "server-data-device.hpp"

#include "core/server.hpp"
#include "protocols/wayland/data-device/data-offer.hpp"

namespace yabe::core::server_seat {
void ServerDataDevice::set_selection(
    std::shared_ptr<data_device::DataSource> source) {  // NOLINT
  const auto current_source = this->selected_.lock();
  if (current_source && current_source != source) {
    current_source->send_cancelled();
  }
  this->selected_ = source;
  auto keyboard_focused_surface =
      server::get().seat.keyboard.get_focused_surface().lock();
  if (!keyboard_focused_surface) {
    return;
  }
  this->send_selection(keyboard_focused_surface->client());
}

void ServerDataDevice::send_selection(wl_client* client) {
  auto client_seat = server::get().seat.get_client_seat(client);
  if (!client_seat) {
    return;
  }

  const auto selected = this->selected_.lock();
  if (!selected) {
    client_seat.value()->data_device.send_selection(std::nullopt);
    return;
  }
  const auto offer =
      proto::wayland::data_device_manager::data_offer::create(client, selected);
  client_seat.value()->data_device.send_data_offer(offer);
  selected->for_each_mime([&offer](const std::string& mime) {
    offer->send_offer(mime);
  });
  client_seat.value()->data_device.send_selection(offer);
}
}  // namespace yabe::core::server_seat
