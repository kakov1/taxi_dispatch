CREATE TABLE IF NOT EXISTS drivers (
    id VARCHAR(64) PRIMARY KEY,
    name VARCHAR(255) NOT NULL,
    car_plate VARCHAR(20) NOT NULL,
    status VARCHAR(50) DEFAULT 'offline',
    last_lat DOUBLE PRECISION,
    last_lon DOUBLE PRECISION,
    updated_at TIMESTAMP WITH TIME ZONE DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS orders (
    id UUID PRIMARY KEY,
    user_id UUID NOT NULL,
    driver_id VARCHAR(64) REFERENCES drivers(id),
    start_lat DOUBLE PRECISION NOT NULL,
    start_lon DOUBLE PRECISION NOT NULL,
    status VARCHAR(50) DEFAULT 'searching',
    created_at TIMESTAMP WITH TIME ZONE DEFAULT NOW()
);

CREATE INDEX IF NOT EXISTS idx_orders_status ON orders(status) WHERE status = 'searching';

CREATE UNIQUE INDEX IF NOT EXISTS idx_one_active_order_per_driver ON orders(driver_id) WHERE status = 'assigned';

CREATE UNIQUE INDEX IF NOT EXISTS idx_one_active_order_per_user ON orders(user_id) WHERE status = 'assigned';