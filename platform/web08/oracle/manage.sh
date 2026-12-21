#!/bin/sh
set -eu
cd "$(dirname "$0")"
umask 077
case "${1:-status}" in
 init)
  mkdir -p private/data/storage private/data/backups
  chmod 700 private
  for k in db root; do
    if [ ! -s private/$k ]; then openssl rand -hex 32 > private/$k; fi
    chmod 444 private/$k
  done
  if [ ! -d private/data/public ]; then cp -R seed private/data/public; fi
  chown -R 1000:1000 private/data
  docker compose build api
  docker compose up -d --wait mysql
  ;;
 start) docker compose up -d --wait api ;;
 public) test -s private/tunnel; chmod 444 private/tunnel; docker compose --profile public up -d --wait ;;
 stop) docker compose --profile public stop ;;
 restart) docker compose restart api ;;
 logs) docker compose logs --tail 80 api ;;
 restore) docker compose stop api; chown -R 1000:1000 private/data; docker compose run --rm api node server.js restore "$2" ;;
 r2-init|r2-backup)
  export RESTIC_PASSWORD_FILE="$PWD/private/restic.key"
  set -a
  . ./private/r2.env
  set +a
  if [ "$1" = r2-init ]; then
   if [ ! -s "$RESTIC_PASSWORD_FILE" ]; then openssl rand -hex 32 > "$RESTIC_PASSWORD_FILE"; fi
   restic init
   exit
  fi
  docker compose exec -T api node server.js backup
  restic backup private/data/backups
  restic forget --keep-daily 7 --keep-weekly 4 --keep-monthly 3
  ;;
 backup|moderator) docker compose exec -T api node server.js "$@" ;;
 status) docker compose --profile public ps; df -h . ;;
 *) exit 2 ;;
esac
