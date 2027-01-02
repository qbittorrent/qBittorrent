#!/bin/sh
# Run against a disposable OIDC-enabled WebUI with a trusted HTTPS certificate.
set -eu
base=${1:?Expected the public WebUI URL including a trailing slash}
jar=$(mktemp)
headers=$(mktemp)
trap 'rm -f "$jar" "$headers"' EXIT

request() {
    curl -sS -b "$jar" -c "$jar" -D "$headers" -o /dev/null -w '%{http_code}' "$@"
}

callback="${base}api/v2/auth/oidcCallback"
api="${base}api/v2/torrents/info"
test "$(request "$api")" = 403
curl -fsS "$base" | grep -q 'href="api/v2/auth/oidc"'
test "$(request "${base}api/v2/auth/oidc")" = 302
grep -qi '^set-cookie: __Host-QBT_OIDC_' "$headers"
grep -qi '^set-cookie: .*secure' "$headers"
grep -qi '^set-cookie: .*httponly' "$headers"
grep -qi '^set-cookie: .*samesite=lax' "$headers"
grep -qi '^cache-control: no-store' "$headers"
grep -qi '^referrer-policy: no-referrer' "$headers"
location=$(sed -n 's/^[Ll]ocation: //p' "$headers" | tr -d '\r')
case "$location" in
    https://*) ;;
    *) exit 1 ;;
esac
query=$(printf '%s\n' "$location" | tr '&' '\n')
printf '%s\n' "$query" | grep -q '^code_challenge_method=S256$'
printf '%s\n' "$query" | grep -Eq '^code_challenge=[a-zA-Z0-9_-]{43}$'
printf '%s\n' "$query" | grep -Eq '^nonce=.+$'
printf '%s\n' "$query" | grep -q '^scope=openid$'
state=$(printf '%s\n' "$query" | sed -n 's/^state=//p')
test -n "$state"
test "$(request "$callback?state=$state&state=wrong&code=invalid")" = 403
test "$(request "$callback?state=wrong&code=invalid")" = 403

if test -z "${2:-}"; then
    test "$(request "$callback?state=$state&error=access_denied")" = 403
    test "$(request "$callback?state=$state&code=invalid")" = 403
    exit 0
fi

# The optional second argument is a cookie jar for an authenticated test
# provider account with consent already granted. Do not follow redirects.
case "$(curl -sS -b "$2" -D "$headers" -o /dev/null -w '%{http_code}' "$location")" in
    302|303) ;;
    *) exit 1 ;;
esac
redirect=$(sed -n 's/^[Ll]ocation: //p' "$headers" | tr -d '\r')
case "$redirect" in
    "$callback"\?*) ;;
    *) exit 1 ;;
esac
# A provider error also returns 403 at the callback, without testing the subject restriction.
params=$(printf '%s\n' "${redirect#*\?}" | tr '&' '\n')
if printf '%s\n' "$params" | grep -Eq '^[^=]*%|^error(=|$)'; then
    exit 1
fi
test "$(printf '%s\n' "$params" | sed -n 's/^state=//p')" = "$state"
test "$(printf '%s\n' "$params" | grep -c '^code=')" = 1
printf '%s\n' "$params" | grep -q '^code=.'
test "$(curl -sS -o /dev/null -w '%{http_code}' "$redirect")" = 403
test "$(request "$redirect")" = "${3:-303}"
if test "${3:-303}" = 403; then
    test "$(request "$redirect")" = 403
    test "$(request "$api")" = 403
    echo "Access denied. Repeat with this account's subject configured to check the cause."
    exit 0
fi
test "$(request "$redirect")" = 403
test "$(request "$api")" = 200
test "$(request -X POST "${base}api/v2/auth/logout")" = 200
test "$(request "$api")" = 403
