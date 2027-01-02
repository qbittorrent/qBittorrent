# qBittorrent WebUI

[![GitHub Actions CI Status](https://github.com/qbittorrent/qBittorrent/actions/workflows/ci_webui.yaml/badge.svg)](https://github.com/qbittorrent/qBittorrent/actions/workflows/ci_webui.yaml)

## Development Workflow

0. Prerequisite

   * [npm](https://docs.npmjs.com/cli/) installed

1. Setup development environment

   ```shell
   npm ci
   ```

2. Run static analyzer

   ```shell
   npm run lint
   ```

3. Apply formatting

   ```shell
   npm run format
   ```

## Supported Browser Versions

The upper bound is always the latest stable release.

| Browser        | Lower bound                                             |
| -------------- | ------------------------------------------------------- |
| Chrome         | [The release from 1 year ago][Chrome-lower-bound-link]  |
| Firefox        | [The release from 1 year ago][Firefox-lower-bound-link] |
| Microsoft Edge | [The release from 1 year ago][MSEdge-lower-bound-link]  |
| Safari         | [The release from 1 year ago][Safari-lower-bound-link]  |

[Supported browsers table](https://browsersl.ist/?results#q=Chrome+%3E+0+and+last+1+year%0AEdge+%3E+0+and+last+1+year%0AFirefox+%3E+0+and+last+1+year%0ASafari+%3E+0+and+last+1+year)

[Chrome-lower-bound-link]: https://browsersl.ist/?results#q=Chrome+%3E+0+and+last+1+year
[Firefox-lower-bound-link]: https://browsersl.ist/?results#q=Firefox+%3E+0+and+last+1+year
[MSEdge-lower-bound-link]: https://browsersl.ist/?results#q=Edge+%3E+0+and+last+1+year
[Safari-lower-bound-link]: https://browsersl.ist/?results#q=Safari+%3E+0+and+last+1+year

## OpenID Connect login

Build with `-DOIDC=ON` to enable the optional WebUI integration. This requires Qt NetworkAuth and libjwt 3.6.1 or later with JWKS support.

Register a public OpenID Connect client with Authorization Code, PKCE S256, the `openid` scope and RS256 ID tokens. The provider must advertise S256 in discovery. For a WebUI at `https://app.example.org/qbt/`, register the exact redirect URI `https://app.example.org/qbt/api/v2/auth/oidcCallback`.

Set these environment variables for the qBittorrent process and restart it.

```sh
QBT_OIDC_ISSUER=https://id.example.org/tenant
QBT_OIDC_CLIENT_ID=qbittorrent
QBT_OIDC_SUBJECT=example-subject
QBT_OIDC_WEBUI_URL=https://app.example.org/qbt/
```

Use the exact issuer and subject from the provider's registration. The subject can differ across clients. This identity gets full WebUI administrative access. The ID token must name the client ID as its sole audience and have been issued within the last 150 seconds. Keep the server clock synchronized. By default, the WebUI offers OpenID Connect alongside the local login when all four variables are configured.

Use a dedicated HTTPS host with Host validation, CSRF protection and secure cookies enabled. If a reverse proxy terminates TLS, restrict the WebUI listener to the proxy, enable reverse proxy support, configure the trusted proxy list and overwrite the forwarded host and protocol. Strip the configured prefix on incoming requests and keep the trailing slash on the public URL. Use a single slash between path segments and only letters, digits, dots, hyphens, underscores and tildes within each segment. Reject encoded paths and dot segments before the proxy normalizes the request. Exclude callback queries from access logs.

Expose the callback only at the registered public path. Have the proxy reject alternate prefixes and direct requests to the backend. Overwrite `X-Forwarded-Prefix` with the stripped prefix including the trailing slash (`/qbt/` in this example). Forward the real client address from the trusted proxy. The WebUI allows four pending logins per address, eight concurrent discovery requests and 32 pending logins in total for up to two minutes. Clients sharing an address share the limit. Rate-limit login starts at the proxy per address and across all clients. If login availability is required under distributed load, restrict starts to trusted clients or reserve capacity for them. For example, admit at most six untrusted starts per two minutes across all addresses, including bursts. Keep the callback reachable for admitted clients. Abandoned logins can block new starts until slots expire.

Each successful callback creates a regular WebUI session and revokes the previous session identified by the cookie sent with that callback. Concurrent logins can create separate sessions. Logging out ends the current session. The provider can still have an active login. To revoke access, remove the subject, restart qBittorrent and invalidate existing sessions.

### Require OpenID Connect

Once the OpenID Connect login works, set `QBT_OIDC_REQUIRED=1` and restart qBittorrent. Opening the signed-out WebUI starts sign-in at the provider. Following a cross-origin link or opening the page after logging out in the same browser session shows a sign-in link. Apply the same proxy limits to login starts at the WebUI root and `index.html` as at `api/v2/auth/oidc`.

This setting disables the password form, `/api/v2/auth/login`, HTTP Basic authentication and the localhost and subnet authentication exemptions. Existing API keys still work for WebAPI calls.

The WebUI sets a browser-session cookie at sign-in. The configured WebUI idle timeout still applies.

If the provider is unavailable, the configuration is incomplete or the build lacks OIDC support, password login stays disabled. Keep access to the service configuration and retain the local password. To restore the previous login methods, unset `QBT_OIDC_REQUIRED` and restart qBittorrent.

### Testing

With `QBT_OIDC_REQUIRED` unset, run `sh test/webui-oidc.sh https://app.example.org/qbt/` against a disposable instance to check the login link, authorization request and cancellation. Pass a curl cookie jar for an authenticated test account with consent already granted as the second argument to exercise the callback, torrent API, replay protection and logout. For an unassigned account, pass `403` as the third argument. A 403 alone leaves the cause unknown. To check the subject restriction, change only `QBT_OIDC_SUBJECT` to that account's subject, restart the disposable instance and repeat with the same jar without the third argument. Expect success, then restore the original subject and verify denial again. Keep the cookie jars private and discard them after testing.

For a local provider test, use Node.js 22 or later in an isolated environment. Generate a short-lived test certificate for `127.0.0.1` and add it to the isolated environment's trust store used by Qt. Run `node test/webui-oidc.mjs /path/to/qbittorrent-nox certificate.pem key.pem`. The test creates a temporary profile, starts an HTTPS provider and checks the verifier against the S256 challenge, callback replay, cancellation, signed claims and session access. It also checks required sign-in, API key access and password recovery after a restart.
