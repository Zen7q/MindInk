#!/usr/bin/env bash
set -euo pipefail

# Install only on the target Pi, never on the development Mac.
if [[ "$(uname -s)" != Linux || "$(uname -m)" != aarch64 ]]; then
  printf '%s\n' 'Потрібна Raspberry Pi OS 64-bit (Linux aarch64). Цей інсталятор запускайте на Pi.' >&2
  exit 1
fi
if [[ "${EUID}" != 0 ]]; then
  printf '%s\n' 'Запустіть: sudo bash install.sh' >&2
  exit 1
fi
source /etc/os-release
if [[ "${ID}" != debian && "${ID}" != raspbian ]]; then
  printf '%s\n' 'Підтримується Raspberry Pi OS / Debian 64-bit.' >&2
  exit 1
fi
case "${VERSION_CODENAME:-}" in
  bookworm|trixie) ;;
  *) printf '%s\n' 'Підтримуються Debian/Raspberry Pi OS bookworm або trixie.' >&2; exit 1 ;;
esac
SOURCE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
INSTALL_DIR=/opt/mindink
if [[ -L "${INSTALL_DIR}" ]]; then
  printf '%s\n' '/opt/mindink не може бути symlink.' >&2
  exit 1
fi
if ! command -v docker >/dev/null || ! docker compose version >/dev/null 2>&1; then
  # Official Docker apt repository for Debian arm64; do not remove existing installations.
  if dpkg-query -W -f='${Status}' docker.io 2>/dev/null | grep -q 'install ok installed'; then
    printf '%s\n' 'Виявлено docker.io без Compose plugin. Встановіть Compose v2 для наявного Docker і повторіть; інсталятор не видаляє Docker.' >&2
    exit 1
  fi
  apt-get update
  apt-get install -y ca-certificates curl
  install -m 0755 -d /etc/apt/keyrings
  curl --fail --show-error --silent --location --proto '=https' \
    https://download.docker.com/linux/debian/gpg -o /etc/apt/keyrings/docker.asc
  chmod a+r /etc/apt/keyrings/docker.asc
  cat > /etc/apt/sources.list.d/docker.sources <<REPO
Types: deb
URIs: https://download.docker.com/linux/debian
Suites: ${VERSION_CODENAME}
Components: stable
Architectures: arm64
Signed-By: /etc/apt/keyrings/docker.asc
REPO
  apt-get update
  apt-get install -y docker-ce docker-ce-cli containerd.io docker-buildx-plugin docker-compose-plugin
fi
systemctl enable --now docker
install -d -m 0755 "${INSTALL_DIR}"
if [[ "${SOURCE_DIR}" != "${INSTALL_DIR}" ]]; then
  install -m 0644 "${SOURCE_DIR}/.dockerignore" "${INSTALL_DIR}/.dockerignore"
  tar -C "${SOURCE_DIR}" --exclude='__pycache__' --exclude='*.egg-info' --exclude='.pytest_cache' \
    -cf - backend deploy | tar -C "${INSTALL_DIR}" -xf -
fi
DATA_OWNER="${SUDO_UID:-10001}"
DATA_GROUP="${SUDO_GID:-10001}"
if [[ "${DATA_OWNER}" == 0 ]]; then DATA_OWNER=10001; DATA_GROUP=10001; fi
# Retain the existing storage owner when an update is run by a different administrator.
if [[ -f "${INSTALL_DIR}/data/config/admin-key" ]]; then
  DATA_OWNER="$(stat -c '%u' "${INSTALL_DIR}/data/config/admin-key")"
  DATA_GROUP="$(stat -c '%g' "${INSTALL_DIR}/data/config/admin-key")"
fi
printf 'MINDINK_UID=%s\nMINDINK_GID=%s\n' "${DATA_OWNER}" "${DATA_GROUP}" > "${INSTALL_DIR}/deploy/runtime.env"
install -d -o "${DATA_OWNER}" -g "${DATA_GROUP}" -m 2770 "${INSTALL_DIR}/data"
for part in vault chroma queue books; do
  install -d -o "${DATA_OWNER}" -g "${DATA_GROUP}" -m 2770 "${INSTALL_DIR}/data/${part}"
done
install -d -o "${DATA_OWNER}" -g "${DATA_GROUP}" -m 0700 "${INSTALL_DIR}/data/config"
# First-run key is a URL fragment: it is not sent in HTTP request URLs or access logs.
if [[ ! -f "${INSTALL_DIR}/data/config/admin-key" ]]; then
  (umask 077; od -An -N32 -tx1 /dev/urandom | tr -d ' \n' > "${INSTALL_DIR}/data/config/admin-key")
  chown "${DATA_OWNER}:${DATA_GROUP}" "${INSTALL_DIR}/data/config/admin-key"
fi
DOCKER_BIN="$(command -v docker)"
"${DOCKER_BIN}" compose --env-file "${INSTALL_DIR}/deploy/runtime.env" -f "${INSTALL_DIR}/deploy/compose.pi.yml" build
cat > /etc/systemd/system/mindink.service <<UNIT
[Unit]
Description=MindInk background appliance
Requires=docker.service
After=network-online.target docker.service
Wants=network-online.target

[Service]
Type=oneshot
RemainAfterExit=yes
WorkingDirectory=/opt/mindink
ExecStart=${DOCKER_BIN} compose --env-file /opt/mindink/deploy/runtime.env -f /opt/mindink/deploy/compose.pi.yml up -d --remove-orphans --wait --wait-timeout 90
ExecStop=${DOCKER_BIN} compose --env-file /opt/mindink/deploy/runtime.env -f /opt/mindink/deploy/compose.pi.yml stop
TimeoutStartSec=120
TimeoutStopSec=90

[Install]
WantedBy=multi-user.target
UNIT
systemctl daemon-reload
systemctl enable mindink.service
# Explicitly recreate after a build even when the oneshot service is already active.
"${DOCKER_BIN}" compose --env-file "${INSTALL_DIR}/deploy/runtime.env" -f "${INSTALL_DIR}/deploy/compose.pi.yml" up -d --remove-orphans --wait --wait-timeout 90
systemctl start mindink.service
MINDINK_IP="$(hostname -I | awk '{print $1}')"
printf '\n%s\n' 'MindInk встановлено. Фонову службу й автозапуск увімкнено.'
printf '%s\n' 'Відкрийте це персональне посилання з комп’ютера у своїй домашній мережі:'
printf 'http://%s:8080/#code=%s\n' "${MINDINK_IP:-raspberrypi.local}" "$(cat "${INSTALL_DIR}/data/config/admin-key")"
printf '%s\n' 'У браузері вставте Gemini API key → Перевірити Gemini → Зберегти й запустити.'
printf '%s\n' 'Нотатки: /opt/mindink/data/vault · Журнал: sudo docker compose --env-file /opt/mindink/deploy/runtime.env -f /opt/mindink/deploy/compose.pi.yml logs --tail=100'
