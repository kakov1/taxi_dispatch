#include "order_finish.hpp"

#include <userver/components/component_context.hpp>
#include <userver/formats/json.hpp>
#include <userver/server/handlers/exceptions.hpp>

namespace taxi::api {

OrderFinish::OrderFinish(const userver::components::ComponentConfig &config,
                         const userver::components::ComponentContext &context)
    : HttpHandlerJsonBase(config, context),
      pg_cluster_(
          context.FindComponent<userver::components::Postgres>("postgres-db")
              .GetCluster()),
      spatial_cache_(context.FindComponent<geo::SpatialCache>()) {}

userver::formats::json::Value OrderFinish::HandleRequestJsonThrow(
    const userver::server::http::HttpRequest &request,
    const userver::formats::json::Value &request_body,
    userver::server::request::RequestContext &) const {
  std::string order_id, driver_id;
  double lat = 0.0, lon = 0.0;

  try {
    order_id = request_body["order_id"].As<std::string>();
    driver_id = request_body["driver_id"].As<std::string>();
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

  auto trx =
      pg_cluster_->Begin(userver::storages::postgres::TransactionOptions{});

  auto res = trx.Execute(
      "UPDATE orders SET status = 'finished' "
      "WHERE id = $1::uuid AND driver_id = $2 AND status = 'assigned' "
      "RETURNING id",
      order_id, driver_id);

  if (res.IsEmpty()) {
    trx.Rollback();
    request.SetResponseStatus(userver::server::http::HttpStatus::kConflict);
    return userver::formats::json::MakeObject("error",
                                              "Invalid order or driver");
  }

  trx.Execute("UPDATE drivers SET status = 'active', last_lat = $2, last_lon = "
              "$3 WHERE id = $1",
              driver_id, lat, lon);
  trx.Commit();

  spatial_cache_.UpdateDriverPosition(driver_id, lat, lon);

  return userver::formats::json::MakeObject("status", "ok");
}

} // namespace taxi::api