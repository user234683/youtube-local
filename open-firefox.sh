#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")"

PORT="8080"
SETTINGS_FILE="settings.txt"
VENV_DIR="venv"
PYTHON_BIN="python3"
LOG_FILE=".youtube-local.log"
PID_FILE=".youtube-local.pid"

if [ -f "$SETTINGS_FILE" ]; then
  PORT_FOUND="$(grep -E '^port_number[[:space:]]*=' "$SETTINGS_FILE" | tail -n 1 | sed -E 's/.*=[[:space:]]*([0-9]+).*/\1/' || true)"
  if [[ "$PORT_FOUND" =~ ^[0-9]+$ ]]; then
    PORT="$PORT_FOUND"
  fi
fi

URL="http://localhost:${PORT}/"

{
  if [ ! -d "$VENV_DIR" ]; then
    "$PYTHON_BIN" -m venv "$VENV_DIR"
  fi

  # shellcheck disable=SC1091
  source "$VENV_DIR/bin/activate"

  if [ ! -f "$VENV_DIR/.deps_installed" ]; then
    pip install -r requirements.txt
    touch "$VENV_DIR/.deps_installed"
  fi
} >/dev/null 2>>"$LOG_FILE" || exit 0

is_running() {
  if [ -f "$PID_FILE" ]; then
    PID="$(cat "$PID_FILE" 2>/dev/null || true)"
    if [ -n "${PID:-}" ] && kill -0 "$PID" 2>/dev/null; then
      return 0
    fi
  fi
  return 1
}

port_open() {
  (echo >"/dev/tcp/127.0.0.1/${PORT}") >/dev/null 2>&1
}

if ! port_open; then
  nohup python server.py >>"$LOG_FILE" 2>&1 &
  echo $! > "$PID_FILE"
  for _ in $(seq 1 30); do
    if port_open; then
      break
    fi
    sleep 0.5
  done
fi

nohup firefox --new-tab "$URL" >/dev/null 2>&1 & disown || true
