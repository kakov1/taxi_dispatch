#include "cache/spatial_cache.hpp"
#include "handlers/driver_gateway.hpp"
#include "handlers/matcher.hpp"
#include "handlers/order_finish.hpp"
#include <userver/clients/dns/component.hpp>
#include <userver/components/minimal_server_component_list.hpp>
#include <userver/server/handlers/ping.hpp>
#include <userver/server/handlers/server_monitor.hpp>
#include <userver/testsuite/testsuite_support.hpp>
#include <userver/utils/daemon_run.hpp>

int main(int argc, char *argv[]) {
  auto component_list =
      userver::components::MinimalServerComponentList()
          .Append<userver::server::handlers::Ping>()
          .Append<userver::server::handlers::ServerMonitor>()
          .Append<userver::components::TestsuiteSupport>()
          .Append<userver::clients::dns::Component>()
          .Append<taxi::geo::SpatialCache>()
          .Append<taxi::api::DriverGateway>()
          .Append<taxi::api::Matcher>()
          .Append<taxi::api::OrderFinish>()
          .Append<userver::components::Postgres>("postgres-db");

  return userver::utils::DaemonMain(argc, argv, component_list);
}