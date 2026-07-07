#include "driver_gateway.hpp"

#include <optional>

#include <userver/components/component_context.hpp>
#include <userver/formats/json/value_builder.hpp>
#include <userver/server/handlers/exceptions.hpp>

namespace taxi::api {

DriverGateway::DriverGateway(
    const userver::components::ComponentConfig &config,
    const userver::components::ComponentContext &context)
    : HttpHandlerJsonBase(config, context),
      pg_cluster_(
          context.FindComponent<userver::components::Postgres>("postgres-db")
              .GetCluster()),
      spatial_cache_(context.FindComponent<geo::SpatialCache>()) {}

userver::formats::json::Value DriverGateway::HandleRequestJsonThrow(
    const userver::server::http::HttpRequest &,
    const userver::formats::json::Value &request_body,
    userver::server::request::RequestContext &) const {
  std::string driver_id, name, car_plate;
  double lat = 0.0, lon = 0.0;

  try {
    driver_id = request_body["driver_id"].As<std::string>();
    name = request_body["name"].As<std::optional<std::string>>().value_or(
        "Unknown Driver");
    car_plate =
        request_body["car_plate"].As<std::optional<std::string>>().value_or(
            "Unknown Plate");
    lat = request_body["lat"].As<double>();
    lon = request_body["lon"].As<double>();
  } catch (const std::exception &e) {
    throw userver::server::handlers::ClientError(
        userver::server::handlers::ExternalBody{e.what()});
  }

  if (lat < -90.0 || lat > 90.0 || lon < -180.0 || lon > 180.0) {
    throw userver::server::handlers::ClientError(
        userver::server::handlers::ExternalBody{"Invalid coordinates"});
  }

  const std::string query = R"~(
      INSERT INTO drivers (id, name, car_plate, status, last_lat, last_lon)
      VALUES ($1, $2, $3, 'active', $4, $5)
      ON CONFLICT (id) DO UPDATE
      SET last_lat = EXCLUDED.last_lat,
          last_lon = EXCLUDED.last_lon,
          name = EXCLUDED.name,
          car_plate = EXCLUDED.car_plate,
          status = CASE WHEN drivers.status = 'busy' THEN 'busy' ELSE 'active' END
      RETURNING status
  )~";

  auto res = pg_cluster_->Execute(
      userver::storages::postgres::ClusterHostType::kMaster, query, driver_id,
      name, car_plate, lat, lon);

  if (!res.IsEmpty()) {
    auto status = res[0]["status"].As<std::string>();
    if (status == "active") {
      spatial_cache_.UpdateDriverPosition(driver_id, lat, lon);
    }
  }

  userver::formats::json::ValueBuilder response;
  response["status"] = "ok";
  return response.ExtractValue();
}

} // namespace taxi::api