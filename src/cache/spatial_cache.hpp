#pragma once

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <userver/components/loggable_component_base.hpp>
#include <userver/engine/shared_mutex.hpp>
#include <userver/storages/postgres/cluster.hpp>
#include <userver/utils/periodic_task.hpp>
#include <userver/utils/statistics/entry.hpp>
#include <userver/utils/statistics/writer.hpp>

namespace taxi::geo {

struct DriverInfo {
  std::string id;
  double lat;
  double lon;
  std::chrono::steady_clock::time_point last_update;
};

struct GridCell {
  userver::engine::SharedMutex rw_mutex;
  std::unordered_map<std::string, std::shared_ptr<DriverInfo>> drivers;
};

class SpatialCache final : public userver::components::LoggableComponentBase {
private:
  using CellId = int64_t;
  static constexpr size_t kNumShards = 16;
  static constexpr size_t kGridShards = 64;

  struct IndexShard {
    mutable userver::engine::SharedMutex mutex;
    std::unordered_map<std::string, CellId> driver_to_cell;
  };

  struct GridShard {
    mutable userver::engine::SharedMutex mutex;
    std::unordered_map<CellId, std::unique_ptr<GridCell>> grid;
  };

  std::array<std::unique_ptr<IndexShard>, kNumShards> index_shards_;
  std::array<std::unique_ptr<GridShard>, kGridShards> grid_shards_;

  userver::utils::PeriodicTask gc_task_;
  userver::utils::statistics::Entry statistics_holder_;
  userver::storages::postgres::ClusterPtr pg_cluster_;

  CellId GetCellIndex(double lat, double lon) const;
  std::vector<CellId> GetCellsInRadius(double lat, double lon,
                                       double radius_km) const;
  GridCell *GetOrCreateCell(CellId cell_id);
  size_t GetShardIndex(const std::string &driver_id) const;
  size_t GetGridShardIndex(CellId cell_id) const;
  void DoGarbageCollection();

public:
  static constexpr std::string_view kName = "spatial-cache";

  SpatialCache(const userver::components::ComponentConfig &config,
               const userver::components::ComponentContext &context);
  ~SpatialCache() override;

  void UpdateDriverPosition(
      const std::string &driver_id, double lat, double lon,
      std::optional<std::chrono::steady_clock::time_point> tp = std::nullopt);
  std::vector<std::shared_ptr<const DriverInfo>>
  GetDriversNearby(double lat, double lon, double radius_km) const;

  void AddDriver(
      const std::string &driver_id, double lat, double lon,
      std::optional<std::chrono::steady_clock::time_point> tp = std::nullopt);
  void RemoveDriver(const std::string &driver_id);
};

}