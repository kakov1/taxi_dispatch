import requests
from concurrent.futures import ThreadPoolExecutor

BASE_URL = "http://localhost:8080"

def send_match_request(i):
    user_id = f"77777777-7777-7777-7777-{i:012d}"
    return requests.post(f'{BASE_URL}/v1/order/match', json={"lat": 55.75, "lon": 37.61, "user_id": user_id})

def test_load_match_rps():
    with ThreadPoolExecutor(max_workers=50) as executor:
        futures = [executor.submit(send_match_request, i) for i in range(100)]
        
        for future in futures:
            response = future.result()
            assert response.status_code in [200, 404, 409]