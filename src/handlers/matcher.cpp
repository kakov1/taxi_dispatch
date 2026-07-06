#include "matcher.hpp"
#include <cmath>
#include <limits>
#include <numbers>
#include <userver/components/component_context.hpp>
#include <userver/formats/json.hpp>
#include <userver/server/handlers/exceptions.hpp>

namespace {
double GetHaversineDistance(double lat1, double lon1, double lat2,
                            double lon2) {
  constexpr double kEarthRadiusKm = 6371.0;
  auto to_rad = [](double deg) { return deg * std::numbers::pi / 180.0; };
  double d_lat = to_rad(lat2 - lat1);
  double d_lon = to_rad(lon2 - lon1);
  double a = std::pow(std::sin(d_lat / 2), 2) +
             std::cos(to_rad(lat1)) * std::cos(to_rad(lat2)) *
                 std::pow(std::sin(d_lon / 2), 2);
  return 2 * kEarthRadiusKm * std::asin(std::sqrt(a));
}
} // namespace

namespace taxi::api {

Matcher::Matcher(const userver::components::ComponentConfig &config,
                 const userver::components::ComponentContext &context)
    : userver::server::handlers::HttpHandlerJsonBase(config, context),
      pg_cluster_(
          context.FindComponent<userver::components::Postgres>("postgres-db")
              .GetCluster()),
      spatial_cache_(context.FindComponent<geo::SpatialCache>()) {

  cleanup_task_.Start("order-cleanup", {std::chrono::seconds(60)},
                      [this] { DoCleanup(); });
}

Matcher::~Matcher() { cleanup_task_.Stop(); }

void Matcher::DoCleanup() {
  auto res = pg_cluster_->Execute(
      userver::storages::postgres::ClusterHostType::kMaster,
      "UPDATE orders SET status = 'cancelled' "
      "WHERE status = 'assigned' AND created_at < NOW() - INTERVAL '15 "
      "minutes' "
      "RETURNING driver_id");

  for (auto row : res) {
    auto driver_id = row.As<std::string>();
    pg_cluster_->Execute(userver::storages::postgres::ClusterHostType::kMaster,
                         "UPDATE drivers SET status = 'active' WHERE id = $1",
                         driver_id);
  }
}

userver::formats::json::Value Matcher::HandleRequestJsonThrow(
    const userver::server::http::HttpRequest &request,
    const userver::formats::json::Value &request_body,
    userver::server::request::RequestContext &) const {

  double user_lat = 0.0, user_lon = 0.0;
  std::string user_id;

  try {
    user_lat = request_body["lat"].As<double>();
    user_lon = request_body["lon"].As<double>();
    user_id = request_body["user_id"].As<std::string>();
  } catch (const std::exception &e) {
    throw userver::server::handlers::ClientError(
        userver::server::handlers::ExternalBody{e.what()});
  }

  if (user_lat < -90.0 || user_lat > 90.0 || user_lon < -180.0 ||
      user_lon > 180.0) {
    throw userver::server::handlers::ClientError(
        userver::server::handlers::ExternalBody{"Invalid coordinates"});
  }

  auto existing_order = pg_cluster_->Execute(
      userver::storages::postgres::ClusterHostType::kMaster,
      "SELECT id::text, driver_id FROM orders WHERE user_id = $1::uuid AND "
      "status = 'assigned' LIMIT 1",
      user_id);

  if (!existing_order.IsEmpty()) {
    userver::formats::json::ValueBuilder response;
    response["order_id"] = existing_order[0]["id"].As<std::string>();
    response["driver_id"] = existing_order[0]["driver_id"].As<std::string>();
    response["distance_approx"] = 0.0;
    return response.ExtractValue();
  }

  auto drivers = spatial_cache_.GetDriversNearby(user_lat, user_lon, 3.0);

  if (drivers.empty()) {
    request.SetResponseStatus(userver::server::http::HttpStatus::kNotFound);
    return userver::formats::json::MakeObject("error", "No drivers nearby");
  }

  std::vector<std::pair<double, std::shared_ptr<const geo::DriverInfo>>>
      sorted_drivers;
  for (auto &&driver : drivers) {
    sorted_drivers.emplace_back(
        GetHaversineDistance(user_lat, user_lon, driver->lat, driver->lon),
        driver);
  }

  std::sort(sorted_drivers.begin(), sorted_drivers.end(),
            [](const auto &a, const auto &b) { return a.first < b.first; });

  auto trx =
      pg_cluster_->Begin(userver::storages::postgres::TransactionOptions{});

  std::shared_ptr<const geo::DriverInfo> assigned_driver = nullptr;
  double final_distance = 0.0;

  for (auto &&[dist, driver] : sorted_drivers) {
    auto update_res = trx.Execute("UPDATE drivers SET status = 'busy' WHERE id "
                                  "= $1 AND status = 'active' RETURNING id",
                                  driver->id);

    if (!update_res.IsEmpty()) {
      assigned_driver = driver;
      final_distance = dist;
      break;
    }
  }

  if (!assigned_driver) {
    trx.Rollback();
    request.SetResponseStatus(userver::server::http::HttpStatus::kConflict);
    return userver::formats::json::MakeObject("error",
                                              "All nearby drivers are busy");
  }

  auto order_res = trx.Execute(
      "INSERT INTO orders (id, user_id, driver_id, start_lat, start_lon, "
      "status) VALUES (gen_random_uuid(), $1::uuid, $2, $3, $4, 'assigned') "
      "RETURNING id::text",
      user_id, assigned_driver->id, user_lat, user_lon);

  auto order_id = order_res.AsSingleRow<std::string>();
  trx.Commit();

  spatial_cache_.RemoveDriver(assigned_driver->id);

  userver::formats::json::ValueBuilder response;
  response["order_id"] = order_id;
  response["driver_id"] = assigned_driver->id;
  response["distance_approx"] = final_distance;

  return response.ExtractValue();
}

} // namespace taxi::api