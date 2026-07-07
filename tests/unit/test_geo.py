import requests

BASE_URL = "http://localhost:8080"


def test_matching_over_dateline():
    requests.post(
        f"{BASE_URL}/v1/driver/track",
        json={
            "driver_id": "edge-driver",
            "name": "Bering",
            "car_plate": "X000XX",
            "lat": 65.0,
            "lon": 179.99,
        },
    )

    resp = requests.post(
        f"{BASE_URL}/v1/order/match",
        json={
            "lat": 65.0,
            "lon": -179.99,
            "user_id": "88888888-8888-8888-8888-888888888888",
        },
    )

    assert resp.status_code == 200
    assert resp.json()["driver_id"] == "edge-driver"


def test_invalid_coordinates():
    resp = requests.post(
        f"{BASE_URL}/v1/order/match",
        json={
            "lat": 999.0,
            "lon": 5000.0,
            "user_id": "99999999-9999-9999-9999-999999999999",
        },
    )
    assert resp.status_code == 400
