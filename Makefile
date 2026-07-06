include .env
export

test:
	docker compose exec taxi-backend bash -c \
	"cd /app/build && \
	export POSTGRES_HOST=postgres && \
	export POSTGRES_PORT=5432 && \
	export POSTGRES_USER=$$POSTGRES_USER && \
	export POSTGRES_PASSWORD=$$POSTGRES_PASSWORD && \
	export POSTGRES_DB=$$POSTGRES_DB && \
	./venv-userver-default/bin/pytest ../tests -vv"