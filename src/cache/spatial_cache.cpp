#include "spatial_cache.hpp"
#include <cmath>
#include <numbers>
#include <userver/components/component_config.hpp>
#include <userver/components/component_context.hpp>
#include <userver/components/statistics_storage.hpp>
#include <userver/logging/log.hpp>
#include <userver/storages/postgres/cluster.hpp>
#include <userver/storages/postgres/component.hpp>
#include <userver/utils/datetime.hpp>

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

namespace taxi::geo {

SpatialCache::SpatialCache(const userver::components::ComponentConfig &config,
                           const userver::components::ComponentContext &context)
    : userver::components::LoggableComponentBase(config, context) {
  for (size_t i = 0; i < kNumShards; ++i) {
    index_shards_[i] = std::make_unique<IndexShard>();
  }
  for (size_t i = 0; i < kGridShards; ++i) {
    grid_shards_[i] = std::make_unique<GridShard>();
  }

  auto pg_cluster =
      context.FindComponent<userver::components::Postgres>("postgres-db")
          .GetCluster();

  try {
    auto res = pg_cluster->Execute(
        userver::storages::postgres::ClusterHostType::kMaster,
        "SELECT id, last_lat, last_lon FROM drivers WHERE status = 'active' "
        "AND last_lat IS NOT NULL AND last_lon IS NOT NULL");

    for (auto row : res) {
      UpdateDriverPosition(row["id"].As<std::string>(),
                           row["last_lat"].As<double>(),
                           row["last_lon"].As<double>());
    }
  } catch (const std::exception &e) {
    LOG_WARNING() << "Failed to restore drivers from DB (maybe tables are not "
                     "created yet?): "
                  << e.what();
  }

  auto &storage =
      context.FindComponent<userver::components::StatisticsStorage>()
          .GetStorage();
  statistics_holder_ = storage.RegisterWriter(
      "taxi.spatial_cache", [this](userver::utils::statistics::Writer &writer) {
        size_t total_drivers = 0;
        for (auto &shard : index_shards_) {
          std::shared_lock lock(shard->mutex);
          total_drivers += shard->driver_to_cell.size();
        }
        writer["online_drivers"] = total_drivers;
      });

  gc_task_.Start("gc-task", {std::chrono::seconds(5)},
                 [this] { DoGarbageCollection(); });
}

SpatialCache::~SpatialCache() {
  gc_task_.Stop();
  statistics_holder_.Unregister();
}

void SpatialCache::DoGarbageCollection() {
  auto now = userver::utils::datetime::SteadyNow();
  std::vector<std::string> dead_drivers;

  for (auto &shard : grid_shards_) {
    std::shared_lock grid_lock(shard->mutex);
    for (auto &&[cell_id, cell_ptr] : shard->grid) {
      std::lock_guard lock(cell_ptr->rw_mutex);
      for (auto it = cell_ptr->drivers.begin();
           it != cell_ptr->drivers.end();) {
        if (now - it->second->last_update > std::chrono::seconds(15)) {
          dead_drivers.push_back(it->first);
          it = cell_ptr->drivers.erase(it);
        } else {
          ++it;
        }
      }
    }
  }

  if (!dead_drivers.empty()) {
    for (auto &&id : dead_drivers) {
      size_t shard_idx = GetShardIndex(id);
      std::lock_guard lock(index_shards_[shard_idx]->mutex);
      auto it = index_shards_[shard_idx]->driver_to_cell.find(id);
      if (it != index_shards_[shard_idx]->driver_to_cell.end()) {
        size_t grid_shard_idx = GetGridShardIndex(it->second);
        std::shared_lock grid_lock(grid_shards_[grid_shard_idx]->mutex);
        auto cell_it = grid_shards_[grid_shard_idx]->grid.find(it->second);
        if (cell_it != grid_shards_[grid_shard_idx]->grid.end()) {
          std::shared_lock cell_lock(cell_it->second->rw_mutex);
          if (cell_it->second->drivers.find(id) ==
              cell_it->second->drivers.end()) {
            index_shards_[shard_idx]->driver_to_cell.erase(it);
          }
        }
      }
    }
  }

  for (auto &shard : grid_shards_) {
    std::lock_guard grid_lock(shard->mutex);
    for (auto it = shard->grid.begin(); it != shard->grid.end();) {
      std::lock_guard cell_lock(it->second->rw_mutex);
      if (it->second->drivers.empty()) {
        it = shard->grid.erase(it);
      } else {
        ++it;
      }
    }
  }
}

size_t SpatialCache::GetShardIndex(const std::string &driver_id) const {
  return std::hash<std::string>{}(driver_id) % kNumShards;
}

size_t SpatialCache::GetGridShardIndex(CellId cell_id) const {
  return std::hash<CellId>{}(cell_id) % kGridShards;
}

SpatialCache::CellId SpatialCache::GetCellIndex(double lat, double lon) const {
  int32_t x = static_cast<int32_t>(std::floor(lon * 100.0));
  int32_t y = static_cast<int32_t>(std::floor(lat * 100.0));
  return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) |
         static_cast<uint32_t>(y);
}

std::vector<SpatialCache::CellId>
SpatialCache::GetCellsInRadius(double lat, double lon, double radius_km) const {
  std::vector<CellId> cells;
  constexpr double kKmPerDegreeLat = 111.0;
  double km_per_degree_lon = 111.0 * std::cos(lat * std::numbers::pi / 180.0);
  if (km_per_degree_lon < 1.0)
    km_per_degree_lon = 1.0;

  double lat_diff = radius_km / kKmPerDegreeLat;
  double lon_diff = radius_km / km_per_degree_lon;

  int32_t min_y = static_cast<int32_t>(std::floor((lat - lat_diff) * 100.0));
  int32_t max_y = static_cast<int32_t>(std::floor((lat + lat_diff) * 100.0));
  int32_t min_x = static_cast<int32_t>(std::floor((lon - lon_diff) * 100.0));
  int32_t max_x = static_cast<int32_t>(std::floor((lon + lon_diff) * 100.0));

  for (int32_t y = min_y; y <= max_y; ++y) {
    for (int32_t x = min_x; x <= max_x; ++x) {
      cells.push_back((static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) |
                      static_cast<uint32_t>(y));
    }
  }
  return cells;
}

GridCell *SpatialCache::GetOrCreateCell(CellId cell_id) {
  size_t shard_idx = GetGridShardIndex(cell_id);
  auto &shard = grid_shards_[shard_idx];

  {
    std::shared_lock lock(shard->mutex);
    auto it = shard->grid.find(cell_id);
    if (it != shard->grid.end()) {
      return it->second.get();
    }
  }

  std::lock_guard lock(shard->mutex);
  auto &cell_ptr = shard->grid[cell_id];
  if (!cell_ptr) {
    cell_ptr = std::make_unique<GridCell>();
  }
  return cell_ptr.get();
}

void SpatialCache::UpdateDriverPosition(const std::string &driver_id,
                                        double lat, double lon) {
  CellId new_cell_idx = GetCellIndex(lat, lon);
  std::optional<CellId> old_cell_idx;
  size_t shard_idx = GetShardIndex(driver_id);
  auto &shard = index_shards_[shard_idx];

  {
    std::shared_lock lock(shard->mutex);
    if (auto it = shard->driver_to_cell.find(driver_id);
        it != shard->driver_to_cell.end()) {
      old_cell_idx = it->second;
    }
  }

  if (old_cell_idx && *old_cell_idx != new_cell_idx) {
    GridCell *old_cell = nullptr;
    {
      size_t old_grid_shard_idx = GetGridShardIndex(*old_cell_idx);
      std::shared_lock grid_lock(grid_shards_[old_grid_shard_idx]->mutex);
      if (auto it = grid_shards_[old_grid_shard_idx]->grid.find(*old_cell_idx);
          it != grid_shards_[old_grid_shard_idx]->grid.end()) {
        old_cell = it->second.get();
      }
    }
    if (old_cell) {
      std::lock_guard lock(old_cell->rw_mutex);
      old_cell->drivers.erase(driver_id);
    }
  }

  auto new_driver = std::make_shared<DriverInfo>(
      DriverInfo{driver_id, lat, lon, userver::utils::datetime::SteadyNow()});

  GridCell *new_cell = GetOrCreateCell(new_cell_idx);
  {
    std::lock_guard lock(new_cell->rw_mutex);
    new_cell->drivers[driver_id] = new_driver;
  }

  if (!old_cell_idx || *old_cell_idx != new_cell_idx) {
    std::lock_guard lock(shard->mutex);
    shard->driver_to_cell[driver_id] = new_cell_idx;
  }
}

std::vector<std::shared_ptr<const DriverInfo>>
SpatialCache::GetDriversNearby(double lat, double lon, double radius_km) const {
  std::vector<std::shared_ptr<const DriverInfo>> snapshot;
  auto cells_to_scan = GetCellsInRadius(lat, lon, radius_km);

  for (CellId idx : cells_to_scan) {
    GridCell *target_cell = nullptr;
    size_t grid_shard_idx = GetGridShardIndex(idx);
    {
      std::shared_lock grid_lock(grid_shards_[grid_shard_idx]->mutex);
      auto it = grid_shards_[grid_shard_idx]->grid.find(idx);
      if (it != grid_shards_[grid_shard_idx]->grid.end()) {
        target_cell = it->second.get();
      }
    }

    if (!target_cell)
      continue;

    std::shared_lock cell_lock(target_cell->rw_mutex);
    for (auto &&[id, driver_ptr] : target_cell->drivers) {
      if (GetHaversineDistance(lat, lon, driver_ptr->lat, driver_ptr->lon) <=
          radius_km) {
        snapshot.push_back(driver_ptr);
      }
    }
  }
  return snapshot;
}

void SpatialCache::AddDriver(const std::string &driver_id, double lat,
                             double lon) {
  UpdateDriverPosition(driver_id, lat, lon);
}

void SpatialCache::RemoveDriver(const std::string &driver_id) {
  size_t shard_idx = GetShardIndex(driver_id);
  auto &shard = index_shards_[shard_idx];
  std::optional<CellId> cell_idx;

  {
    std::lock_guard lock(shard->mutex);
    if (auto it = shard->driver_to_cell.find(driver_id);
        it != shard->driver_to_cell.end()) {
      cell_idx = it->second;
      shard->driver_to_cell.erase(it);
    }
  }

  if (cell_idx) {
    GridCell *target_cell = nullptr;
    size_t grid_shard_idx = GetGridShardIndex(*cell_idx);
    {
      std::shared_lock grid_lock(grid_shards_[grid_shard_idx]->mutex);
      if (auto it = grid_shards_[grid_shard_idx]->grid.find(*cell_idx);
          it != grid_shards_[grid_shard_idx]->grid.end()) {
        target_cell = it->second.get();
      }
    }

    if (target_cell) {
      std::lock_guard lock(target_cell->rw_mutex);
      target_cell->drivers.erase(driver_id);
    }
  }
}

} // namespace taxi::geo