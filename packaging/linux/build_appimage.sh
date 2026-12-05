#!/usr/bin/env bash
# Baut das Quansh-AppImage in einem Ubuntu-20.04-Docker-Container (glibc 2.31).
# Dadurch laeuft es auch auf aelteren Distributionen; die eingebettete AppImage-Runtime ist
# statisch gelinkt, das Zielsystem braucht also auch kein FUSE.
# Ergebnis: dist/Quansh-x86_64.AppImage
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
IMAGE=quansh-build:ubuntu20.04

if ! command -v docker >/dev/null 2>&1; then
  echo "docker nicht gefunden." >&2; exit 1
fi
if ! docker info >/dev/null 2>&1; then
  echo "Docker ist installiert, aber der Daemon ist nicht erreichbar." >&2
  echo "Docker starten (oder den Benutzer in die Gruppe 'docker' aufnehmen) und erneut versuchen." >&2
  exit 1
fi

# Das Dockerfile braucht keinen Build-Kontext (kein COPY) -> ueber stdin bauen.
docker build -t "$IMAGE" - < "$ROOT/packaging/linux/Dockerfile"
docker run --rm -u "$(id -u):$(id -g)" -v "$ROOT":/src -w /src "$IMAGE" \
  bash /src/packaging/linux/build_in_container.sh
echo "Fertig: $ROOT/dist/Quansh-x86_64.AppImage"
