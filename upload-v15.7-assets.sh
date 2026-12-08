#!/usr/bin/env bash
# Wait for the v15.7.0 GitHub release to be published by the release workflow,
# then upload the locally built portable ZIP and NSIS installer as extra assets.
set -u
REPO="adamcsaka/lmms-Orion"
TAG="v15.7.0"
DL="/c/Users/ahsoka/Downloads"
TOKEN=$(git -C /c/lmms/lmms-repo remote get-url origin | sed -n 's|.*://[^:]*:\([^@]*\)@.*|\1|p')

AUTH="Authorization: Bearer $TOKEN"
API="https://api.github.com/repos/$REPO"
UP="https://uploads.github.com/repos/$REPO"

echo "Waiting for release $TAG ..."
REL_ID=""
for i in $(seq 1 720); do  # up to ~12h at 60s intervals
  REL_ID=$(curl -s -H "$AUTH" "$API/releases/tags/$TAG" | python -c "import json,sys
try:
    d=json.load(sys.stdin)
    print(d.get('id',''))
except Exception:
    print('')" 2>/dev/null)
  if [ -n "$REL_ID" ] && [ "$REL_ID" != "None" ]; then break; fi
  sleep 60
done

if [ -z "$REL_ID" ] || [ "$REL_ID" = "None" ]; then
  echo "ERROR: release $TAG never appeared"
  exit 1
fi
echo "Release id: $REL_ID — uploading local assets"

for f in "LMMS-Orion-v15.7.zip" "LMMS-Orion-v15.7-setup.exe"; do
  path="$DL/$f"
  if [ ! -f "$path" ]; then echo "missing $path, skipping"; continue; fi
  code=$(curl -s -o /dev/null -w "%{http_code}" -X POST \
    -H "$AUTH" -H "Content-Type: application/zip" \
    --data-binary "@$path" \
    "$UP/releases/$REL_ID/assets?name=$f")
  echo "$f -> HTTP $code"
done
echo "DONE"
