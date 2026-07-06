# Taxi Dispatch Service

A high-performance taxi dispatch backend written in C++ using the **userver** framework, PostgreSQL, and a custom in-memory geospatial index for real-time driver matching.
The project focuses on **low-latency geo search**, **safe concurrent state management**, and **async request handling**.

## Architecture Overview

- **HTTP layer** — async handlers built on `userver`'s coroutine engine (driver tracking, order matching, order finishing)
- **Spatial cache** — sharded in-memory grid index (`shared_mutex`-protected) for fast nearest-driver lookups without hitting the DB on every match
- **PostgreSQL** — source of truth for driver/order state, accessed through `userver::storages::postgres` with transactional updates
- **Matching** — nearest-driver search via the spatial grid, distance refined with the Haversine formula, driver assignment guarded by a conditional transactional update to avoid double-booking

## API

### 1. Track driver location
**POST** `/v1/driver/track`

#### Request
```json
{
  "driver_id": "driver-42",
  "name": "Ivan",
  "car_plate": "A123AA77",
  "lat": 55.7558,
  "lon": 37.6173
}
```
#### Response
```json
{
  "status": "ok"
}
```

---

### 2. Match order with nearest driver
**POST** `/v1/order/match`

#### Request
```json
{
  "user_id": "11111111-1111-1111-1111-111111111111",
  "lat": 55.7559,
  "lon": 37.6174
}
```
#### Response
```json
{
  "order_id": "b3b3b3b3-...",
  "driver_id": "driver-42",
  "distance_approx": 0.42
}
```
Possible statuses: `200 OK`, `404 Not Found` (no drivers nearby), `409 Conflict` (closest driver was just taken).

---

### 3. Finish order
**POST** `/v1/order/finish`

#### Request
```json
{
  "order_id": "b3b3b3b3-...",
  "driver_id": "driver-42",
  "lat": 55.76,
  "lon": 37.62
}
```
#### Response
```json
{
  "status": "ok"
}
```

---

### 4. Metrics
**GET** `/metrics`

Prometheus-compatible metrics, including `taxi.spatial_cache.online_drivers`.

---

## Run Backend with Docker
```bash
docker compose up --build
```
Service will be available at:
```
http://localhost:8080
```

## Run tests
```bash
make test
```
