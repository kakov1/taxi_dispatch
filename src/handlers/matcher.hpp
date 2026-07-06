#pragma once

#include "cache/spatial_cache.hpp"
#include <userver/server/handlers/http_handler_json_base.hpp>
#include <userver/storages/postgres/cluster.hpp>
#include <userver/storages/postgres/component.hpp>
#include <userver/utils/periodic_task.hpp>

namespace taxi::api {

class Matcher final : public userver::server::handlers::HttpHandlerJsonBase {
private:
  userver::storages::postgres::ClusterPtr pg_cluster_;
  geo::SpatialCache &spatial_cache_;
  userver::utils::PeriodicTask cleanup_task_;

  void DoCleanup();

public:
  static constexpr std::string_view kName = "handler-matcher";

  Matcher(const userver::components::ComponentConfig &config,
          const userver::components::ComponentContext &context);
  ~Matcher() override;

  userver::formats::json::Value HandleRequestJsonThrow(
      const userver::server::http::HttpRequest &request,
      const userver::formats::json::Value &request_body,
      userver::server::request::RequestContext &context) const override;
};

} // namespace taxi::api
