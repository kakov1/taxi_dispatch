import os
import pytest
import psycopg2

@pytest.fixture(autouse=True)
def clean_database():
    conn = psycopg2.connect(
        host=os.getenv("POSTGRES_HOST", "postgres"),
        port=os.getenv("POSTGRES_PORT", "5432"),
        user=os.getenv("POSTGRES_USER", "taxi_user"),
        password=os.getenv("POSTGRES_PASSWORD", "password"),
        dbname=os.getenv("POSTGRES_DB", "taxi_db")
    )
    conn.autocommit = True
    
    try:
        with conn.cursor() as cur:
            cur.execute("TRUNCATE drivers, orders CASCADE;")
    finally:
        conn.close()