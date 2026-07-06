#pragma once

#include "cache/spatial_cache.hpp"
#include <userver/server/handlers/http_handler_json_base.hpp>
#include <userver/storages/postgres/cluster.hpp>
#include <userver/storages/postgres/component.hpp>

namespace taxi::api {

class DriverGateway final
    : public userver::server::handlers::HttpHandlerJsonBase {
private:
  userver::storages::postgres::ClusterPtr pg_cluster_;
  geo::SpatialCache &spatial_cache_;

public:
  static constexpr std::string_view kName = "handler-driver-gateway";

  DriverGateway(const userver::components::ComponentConfig &config,
                const userver::components::ComponentContext &context);

  userver::formats::json::Value HandleRequestJsonThrow(
      const userver::server::http::HttpRequest &request,
      const userver::formats::json::Value &request_body,
      userver::server::request::RequestContext &context) const override;
};

} // namespace taxi::api