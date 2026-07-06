import requests

BASE_URL = "http://localhost:8080"

def test_load_match_rps():
    for i in range(100):
        user_id = f"77777777-7777-7777-7777-{i:012d}"
        response = requests.post(f'{BASE_URL}/v1/order/match', json={"lat": 55.75, "lon": 37.61, "user_id": user_id})
        assert response.status_code in [200, 404, 409]