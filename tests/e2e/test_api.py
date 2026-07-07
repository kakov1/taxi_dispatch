import requests
from concurrent.futures import ThreadPoolExecutor

BASE_URL = "http://localhost:8080"
TEST_USER_ID = "22222222-2222-2222-2222-222222222222"


def test_driver_track():
    resp = requests.post(
        f"{BASE_URL}/v1/driver/track",
        json={
            "driver_id": "test-driver",
            "name": "Ivan",
            "car_plate": "A123",
            "lat": 10.0,
            "lon": 10.0,
        },
    )
    assert resp.status_code == 200


def test_order_match_not_found():
    resp = requests.post(
        f"{BASE_URL}/v1/order/match",
        json={"lat": 20.0, "lon": 20.0, "user_id": TEST_USER_ID},
    )
    assert resp.status_code == 404


def test_order_match_success():
    requests.post(
        f"{BASE_URL}/v1/driver/track",
        json={
            "driver_id": "fast-driver-99",
            "name": "Alex",
            "car_plate": "B999BB",
            "lat": 30.0,
            "lon": 30.0,
        },
    )
    resp = requests.post(
        f"{BASE_URL}/v1/order/match",
        json={
            "lat": 30.0,
            "lon": 30.0,
            "user_id": "33333333-3333-3333-3333-333333333333",
        },
    )
    assert resp.status_code == 200
    assert resp.json()["driver_id"] == "fast-driver-99"


def test_race_condition():
    requests.post(
        f"{BASE_URL}/v1/driver/track",
        json={
            "driver_id": "racer-driver",
            "name": "Speedy",
            "car_plate": "X000XX",
            "lat": 40.0,
            "lon": 40.0,
        },
    )

    def match_request():
        return requests.post(
            f"{BASE_URL}/v1/order/match",
            json={
                "lat": 40.0,
                "lon": 40.0,
                "user_id": "44444444-4444-4444-4444-444444444444",
            },
        )

    with ThreadPoolExecutor(max_workers=2) as executor:
        results = list(executor.map(lambda _: match_request(), range(2)))

    statuses = [r.status_code for r in results]
    assert 200 in statuses
    assert 409 in statuses


def test_order_lifecycle():
    user_id = "55555555-5555-5555-5555-555555555555"
    requests.post(
        f"{BASE_URL}/v1/driver/track",
        json={
            "driver_id": "cycle-driver-1",
            "name": "Bob",
            "car_plate": "A001AA",
            "lat": 50.0,
            "lon": 50.0,
        },
    )

    response = requests.post(
        f"{BASE_URL}/v1/order/match",
        json={"lat": 50.0, "lon": 50.0, "user_id": user_id},
    )
    assert response.status_code == 200

    resp_empty = requests.post(
        f"{BASE_URL}/v1/order/match",
        json={"lat": 50.0, "lon": 50.0, "user_id": user_id},
    )
    assert resp_empty.status_code == 200
    assert response.json()["order_id"] == resp_empty.json()["order_id"]


def test_finish_trip():
    lat, lon = 60.0, 40.0
    user_id = "66666666-6666-6666-6666-666666666666"

    requests.post(
        f"{BASE_URL}/v1/driver/track",
        json={
            "driver_id": "cycle-driver-2",
            "name": "Bob",
            "car_plate": "A001AA",
            "lat": lat,
            "lon": lon,
        },
    )

    resp = requests.post(
        f"{BASE_URL}/v1/order/match", json={"lat": lat, "lon": lon, "user_id": user_id}
    )
    assert resp.status_code == 200
    order_id = resp.json()["order_id"]

    requests.post(
        f"{BASE_URL}/v1/order/finish",
        json={
            "order_id": order_id,
            "driver_id": "cycle-driver-2",
            "lat": lat,
            "lon": lon,
        },
    )

    resp_back = requests.post(
        f"{BASE_URL}/v1/order/match", json={"lat": lat, "lon": lon, "user_id": user_id}
    )
    assert resp_back.status_code == 200
    assert resp_back.json()["driver_id"] == "cycle-driver-2"
