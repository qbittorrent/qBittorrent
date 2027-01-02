// Run with Node.js 22+ against an OIDC-enabled qBittorrent-nox.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { createHash, generateKeyPairSync, pbkdf2Sync, randomBytes, sign } from "node:crypto";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer, request } from "node:https";
import { createServer as createSocket } from "node:net";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

assert.equal(process.argv.length, 5, "Expected qBittorrent-nox, certificate and private key paths");
const [binary, cert, key] = process.argv.slice(2).map(path => resolve(path));
const directory = mkdtempSync(join(tmpdir(), "qbt-oidc-"));
const { privateKey, publicKey } = generateKeyPairSync("rsa", { modulusLength: 2048 });
const jwk = { ...publicKey.export({ format: "jwk" }), kid: "test", alg: "RS256", use: "sig" };
const encode = value => Buffer.from(JSON.stringify(value)).toString("base64url");
const host = "127.0.0.1";
let issuer, base, provider, processHandle;
const issuerPath = "/a%2Fb%5C%25";
const prefix = "/qbt/";
const apiKey = "qbt_" + randomBytes(21).toString("base64url");
const password = randomBytes(16).toString("hex");
const basicAuth = "Basic " + Buffer.from("admin:" + password).toString("base64");
let stall;
let exchanges = 0;
let challenge, nonce, scenario, previousSession;

function respond(response, data, status = 200) {
    response.writeHead(status, { "Content-Type": "application/json" });
    response.end(JSON.stringify(data));
}

async function serve(req, response) {
    if (stall?.path === req.url) {
        response.on("close", stall.closed);
        response.writeHead(200);
        response.write("{");
        stall.started();
        return;
    }
    if (req.url === issuerPath + "/.well-known/openid-configuration") {
        return respond(response, {
            issuer: scenario === "discovery" ? issuer + "/other" : issuer,
            authorization_endpoint: issuer + "/authorize",
            token_endpoint: issuer + "/token",
            jwks_uri: issuer + "/keys",
            code_challenge_methods_supported: [scenario === "plain" ? "plain" : "S256"]
        });
    }
    if (req.url === issuerPath + "/keys")
        return respond(response, { keys: [jwk] });
    if (req.url !== issuerPath + "/token" || req.method !== "POST")
        return respond(response, {}, 404);

    ++exchanges;
    let body = "";
    for await (const chunk of req)
        body += chunk;
    const form = new URLSearchParams(body);
    const verifier = form.get("code_verifier") ?? "";
    const digest = createHash("sha256").update(verifier, "ascii").digest("base64url");
    if (form.get("grant_type") !== "authorization_code" || form.get("client_id") !== "webui"
        || form.get("redirect_uri") !== new URL(prefix + "api/v2/auth/oidcCallback", base).href
        || form.get("code") !== "a%+=b" || !/^[a-zA-Z0-9._~-]{43,128}$/.test(verifier)
        || digest !== challenge)
        return respond(response, { error: "invalid_grant" }, 400);

    const now = Math.floor(Date.now() / 1000);
    const changes = {
        issuer: { iss: issuer + "/other" }, audience: { aud: "other" },
        multiple: { aud: ["webui", "other"] }, azp: { azp: "other" },
        nonce: { nonce: "other" }, missingNonce: { nonce: undefined }, subject: { sub: "other" },
        expired: { exp: now - 1 }, future: { iat: now + 60 }, stale: { iat: now - 300 }
    };
    const claims = { iss: issuer, aud: "webui", sub: "allowed", nonce, iat: now, exp: now + 60,
        ...changes[scenario] };
    const header = { alg: scenario === "algorithm" ? "RS512" : "RS256",
        kid: scenario === "key" ? "unknown" : "test" };
    const payload = encode(header) + "." + encode(claims);
    const signature = sign("sha256", Buffer.from(payload), privateKey);
    if (scenario === "signature")
        signature[0] ^= 1;
    respond(response, {
        access_token: "fixture", token_type: scenario === "type" ? undefined : "Bearer",
        id_token: payload + "." + signature.toString("base64url")
    });
}

function get(path, cookie = "", headers = {}, method = "GET", body) {
    return new Promise((resolve, reject) => {
        const req = request(base + path, { method, ca: readFileSync(cert), headers: {
            Cookie: cookie, "X-Forwarded-Proto": "https", "X-Forwarded-Prefix": prefix, ...headers
        } }, res => {
            res.body = "";
            res.setEncoding("utf8");
            res.on("data", chunk => { res.body += chunk; });
            res.on("end", () => resolve(res));
        });
        req.on("error", reject);
        req.setTimeout(10000, () => req.destroy(new Error("WebUI request timed out")));
        req.end(body);
    });
}

async function check(name, start, browserCookie = "") {
    scenario = name;
    const before = exchanges;
    start ??= await get("api/v2/auth/oidc", browserCookie);
    if (name === "plain" || name === "discovery") {
        assert.equal(start.statusCode, 403);
        assert.equal(exchanges, before);
        return;
    }
    assert.equal(start.statusCode, 302);
    const url = new URL(start.headers.location);
    assert.equal(url.origin + url.pathname, issuer + "/authorize");
    const query = url.searchParams;
    assert.equal(query.get("code_challenge_method"), "S256");
    assert.equal(query.get("redirect_uri"), new URL(prefix + "api/v2/auth/oidcCallback", base).href);
    challenge = query.get("code_challenge");
    nonce = query.get("nonce");
    const state = query.get("state");
    assert.ok(challenge && nonce && state);
    const cookie = start.headers["set-cookie"][0].split(";")[0];
    const callback = "api/v2/auth/oidcCallback?" + new URLSearchParams({ state, code: "a%+=b" });
    assert.equal((await get(callback, cookie, { "X-Forwarded-Prefix": "/qbt%2F" })).statusCode, 403);
    assert.equal((await get(callback.replace("oidcCallback", "oidc%43allback"), cookie)).statusCode, 403);
    assert.equal((await get(callback)).statusCode, 403);
    assert.equal((await get(callback + "&state=duplicate", cookie)).statusCode, 403);
    assert.equal(exchanges, before);
    if (name === "cancel") {
        assert.equal((await get(callback + "&error=access_denied", cookie)).statusCode, 403);
        assert.equal((await get(callback, cookie)).statusCode, 403);
        assert.equal(exchanges, before);
        return;
    }
    if (name === "verifier")
        challenge = "wrong";
    const success = name === "valid" || name === "rotate";
    if (name === "rotate")
        browserCookie = previousSession;
    const result = await get(callback, [cookie, browserCookie].filter(Boolean).join("; "));
    assert.equal(result.statusCode, success ? 303 : 403);
    assert.equal((await get(callback, cookie)).statusCode, 403);
    assert.equal(exchanges, before + 1);
    const session = result.headers["set-cookie"]?.[0]?.split(";")[0] ?? "";
    assert.equal((await get("api/v2/torrents/info", session)).statusCode, success ? 200 : 403);
    if (name === "valid")
        previousSession = session;
    if (name === "rotate") {
        assert.notEqual(previousSession, session);
        assert.equal((await get("api/v2/torrents/info", previousSession)).statusCode, 403);
        const logout = await get("api/v2/auth/logout", session, { Origin: new URL(base).origin }, "POST");
        assert.equal(logout.statusCode, 200);
        assert.match(logout.headers["set-cookie"][0], /; secure(?:;|$)/i);
        assert.equal((await get("api/v2/torrents/info", session)).statusCode, 403);
    }
    return result;
}

async function disconnect(path, upstream, cookie = "") {
    const started = Promise.withResolvers();
    const closed = Promise.withResolvers();
    stall = { path: issuerPath + upstream, started: started.resolve, closed: closed.resolve };
    const req = request(base + path, { ca: readFileSync(cert), headers: {
        Cookie: cookie, "X-Forwarded-Proto": "https", "X-Forwarded-Prefix": prefix
    } });
    req.on("error", started.reject);
    req.end();
    await Promise.race([started.promise, delay(3000).then(() => assert.fail("Provider request missing"))]);
    req.destroy();
    await Promise.race([closed.promise, delay(3000).then(() => assert.fail("Provider request still open"))]);
    stall = undefined;
}

async function checkDisconnect() {
    const login = "api/v2/auth/oidc";
    await disconnect(login, "/.well-known/openid-configuration");
    const start = await get(login);
    assert.equal(start.statusCode, 302);
    const state = new URL(start.headers.location).searchParams.get("state");
    const cookie = start.headers["set-cookie"][0].split(";")[0];
    const callback = login + "Callback?state=" + state + "&code=fixture";
    await disconnect(callback, "/token", cookie);
    assert.equal((await get(callback, cookie)).statusCode, 403);
    console.log("disconnect passed");
}

async function checkLimit(addresses) {
    const pending = [];
    const startLogin = address => get("api/v2/auth/oidc", "", { "X-Forwarded-For": "192.0.2." + address });
    for (let address = 1; address <= addresses; ++address) {
        for (let i = 0; i < 4; ++i) {
            const start = await startLogin(address);
            assert.equal(start.statusCode, 302);
            pending.push(start);
        }
    }
    const blocked = addresses === 1 ? 1 : addresses + 1;
    assert.equal((await startLogin(blocked)).statusCode, 403);
    for (const start of pending) {
        const state = new URL(start.headers.location).searchParams.get("state");
        const cookie = start.headers["set-cookie"][0].split(";")[0];
        assert.equal((await get("api/v2/auth/oidcCallback?error=access_denied&state=" + state, cookie)).statusCode, 403);
    }
    console.log("attempt limit for " + addresses + " addresses passed");
}

async function stop() {
    if (processHandle && processHandle.exitCode === null && processHandle.signalCode === null) {
        const exited = new Promise(resolve => processHandle.once("exit", resolve));
        processHandle.kill();
        await exited;
    }
}

async function launch(port, overrides = {}) {
    processHandle = spawn(binary, ["--profile=" + directory, "--confirm-legal-notice", "--webui-port=" + port], {
        stdio: "ignore",
        env: { ...process.env, QBT_OIDC_REQUIRED: "", QBT_OIDC_ISSUER: issuer, QBT_OIDC_CLIENT_ID: "webui",
            QBT_OIDC_SUBJECT: "allowed", QBT_OIDC_WEBUI_URL: new URL(prefix, base).href, ...overrides }
    });
    processHandle.on("error", () => { processHandle = null; });
    for (let attempt = 0; ; ++attempt) {
        try {
            // Probe an API route so readiness does not start a sign-in attempt.
            await get("api/v2/torrents/info");
            return;
        }
        catch (error) {
            if (attempt === 50 || !processHandle || processHandle.exitCode !== null)
                throw error;
            await delay(100);
        }
    }
}

function passwordLogin(cookie = "", headers = {}) {
    return get("api/v2/auth/login", cookie, { "Content-Type": "application/x-www-form-urlencoded", ...headers }, "POST",
        new URLSearchParams({ username: "admin", password }).toString());
}

function changeSessionTimeout() {
    return get("api/v2/app/setPreferences", "", {
        "Content-Type": "application/x-www-form-urlencoded", "X-API-Key": apiKey
    }, "POST", new URLSearchParams({ json: JSON.stringify({ web_ui_session_timeout: 120 }) }).toString());
}

try {
    provider = createServer({ key: readFileSync(key), cert: readFileSync(cert) }, serve);
    await new Promise(resolve => provider.listen(0, host, resolve));
    issuer = "https://" + host + ":" + provider.address().port + issuerPath;
    const socket = createSocket();
    await new Promise(resolve => socket.listen(0, host, resolve));
    const port = socket.address().port;
    await new Promise(resolve => socket.close(resolve));
    base = "https://" + host + ":" + port + "/";
    const config = join(directory, "qBittorrent", "config");
    mkdirSync(config, { recursive: true });
    const configPath = join(config, "qBittorrent.conf");
    const salt = randomBytes(16);
    const hash = salt.toString("base64") + ":" + pbkdf2Sync(password, salt, 100000, 64, "sha512").toString("base64");
    const settings = [
        "[Preferences]", "WebUI\\Address=" + host, "WebUI\\HTTPS\\Enabled=true",
        "WebUI\\HTTPS\\CertificatePath=" + cert, "WebUI\\HTTPS\\KeyPath=" + key,
        "WebUI\\ReverseProxySupportEnabled=true", "WebUI\\TrustedReverseProxiesList=" + host,
        "WebUI\\APIKey=" + apiKey, 'WebUI\\Password_PBKDF2="@ByteArray(' + hash + ')"'
    ].join("\n");
    writeFileSync(configPath, settings);
    await launch(port);
    assert.match((await get("")).body, /<form\b/);
    const localLogin = await passwordLogin();
    assert.equal(localLogin.statusCode, 204);
    assert.equal((await changeSessionTimeout()).statusCode, 200);
    const localCookie = localLogin.headers["set-cookie"][0].split(";")[0];
    assert.match((await get("api/v2/torrents/info", localCookie)).headers["set-cookie"][0], /expires=/i);
    assert.equal((await get("api/v2/torrents/info", "", { Authorization: basicAuth })).statusCode, 200);
    console.log("default password login passed");
    for (const protocol of ["", "http", "https, http"]) {
        const result = await get("api/v2/auth/oidc", "", { "X-Forwarded-Proto": protocol });
        assert.equal(result.statusCode, 403);
    }
    console.log("forwarded protocol passed");
    for (const path of ["/", "/qbt", "/qbt//", "/qbt%2F"]) {
        assert.equal((await get("api/v2/auth/oidc", "", { "X-Forwarded-Prefix": path })).statusCode, 403);
    }
    console.log("exact prefix passed");
    for (const headers of [{ "X-API-Key": apiKey }, { Authorization: "Bearer " + apiKey }]) {
        assert.equal((await get("api/v2/torrents/info", "", headers)).statusCode, 200);
    }
    console.log("API key passed");
    await checkDisconnect();
    await checkLimit(1);
    await checkLimit(8);
    for (const name of ["plain", "discovery", "cancel", "verifier", "signature", "issuer", "audience",
        "multiple", "azp", "nonce", "missingNonce", "algorithm", "key", "subject", "expired",
        "future", "stale", "type", "valid", "rotate"]) {
        await check(name);
        console.log(name + " passed");
    }
    await stop();
    writeFileSync(configPath, settings + "\nWebUI\\LocalHostAuth=false\n"
        + "WebUI\\AuthSubnetWhitelistEnabled=true\nWebUI\\AuthSubnetWhitelist=192.0.2.0/24\n");
    await launch(port, { QBT_OIDC_REQUIRED: "1" });
    const externalNavigation = await get("", "", { "Sec-Fetch-Site": "cross-site" });
    assert.equal(externalNavigation.statusCode, 200);
    assert.match(externalNavigation.body, /href="api\/v2\/auth\/oidc"/);
    assert.equal(externalNavigation.headers["set-cookie"], undefined);
    const redirect = await get("");
    assert.equal(redirect.statusCode, 302, "Required OIDC starts sign-in at the WebUI root");
    assert.equal(new URL(redirect.headers.location).origin, new URL(issuer).origin);
    assert.doesNotMatch(redirect.body, /<form\b/);
    const api = "api/v2/torrents/info";
    assert.equal((await passwordLogin()).statusCode, 403);
    assert.equal((await get(api)).statusCode, 403);
    assert.equal((await get(api, "", { "X-Forwarded-For": "192.0.2.1" })).statusCode, 403);
    assert.equal((await get(api, "", { Authorization: basicAuth, "X-Forwarded-For": "198.51.100.1" })).statusCode, 403);
    assert.equal((await get(api, "", { "X-API-Key": apiKey })).statusCode, 200);
    const oidcLogin = await check("valid", redirect);
    assert.equal((await changeSessionTimeout()).statusCode, 200);
    const authenticatedRequest = await get(api, previousSession);
    assert.equal(authenticatedRequest.statusCode, 200);
    assert.equal(authenticatedRequest.headers["set-cookie"], undefined,
        "An authenticated response must not overwrite a later logout cookie");
    assert.doesNotMatch(oidcLogin.headers["set-cookie"][0], /expires=/i);
    assert.equal((await get("", previousSession)).statusCode, 200);
    assert.equal((await passwordLogin(previousSession)).statusCode, 403);
    const pending = await get("api/v2/auth/oidc", previousSession);
    assert.equal(pending.statusCode, 302);
    const pendingState = new URL(pending.headers.location).searchParams.get("state");
    const pendingCookie = pending.headers["set-cookie"][0].split(";")[0];
    const logout = await get("api/v2/auth/logout", previousSession + "; " + pendingCookie,
        { Origin: new URL(base).origin }, "POST");
    assert.equal(logout.statusCode, 200);
    const signedOut = logout.headers["set-cookie"][0].split(";")[0];
    for (const path of ["", "index.html"]) {
        const landing = await get(path, signedOut);
        assert.equal(landing.statusCode, 200);
        assert.match(landing.body, /href="api\/v2\/auth\/oidc"/);
        assert.doesNotMatch(landing.body, /<form\b/);
    }
    assert.equal((await get(api, previousSession)).statusCode, 403);
    assert.equal((await get(api, signedOut)).statusCode, 403);
    const beforeLateCallback = exchanges;
    const lateCallback = "api/v2/auth/oidcCallback?" + new URLSearchParams({ state: pendingState, code: "a%+=b" });
    assert.equal((await get(lateCallback, pendingCookie + "; " + signedOut)).statusCode, 403);
    assert.equal(exchanges, beforeLateCallback);
    await check("valid", undefined, signedOut);
    assert.equal((await get("", previousSession)).statusCode, 200);
    console.log("required sign-in and logout passed");

    await stop();
    await launch(port, { QBT_OIDC_REQUIRED: "1", QBT_OIDC_ISSUER: "" });
    assert.equal((await get("")).statusCode, 503);
    assert.equal((await get(api)).statusCode, 403);
    assert.equal((await passwordLogin()).statusCode, 403);
    assert.equal((await get(api, "", { Authorization: "Bearer " + apiKey })).statusCode, 200);
    await stop();
    await launch(port, { QBT_OIDC_ISSUER: "" });
    const externalClient = { "X-Forwarded-For": "198.51.100.1" };
    assert.match((await get("", "", externalClient)).body, /<form\b/);
    assert.equal((await passwordLogin("", externalClient)).statusCode, 204);
    assert.equal((await get(api, signedOut, { ...externalClient, Authorization: basicAuth })).statusCode, 200);
    assert.equal((await get(api)).statusCode, 200);
    assert.equal((await get(api, "", { "X-Forwarded-For": "192.0.2.1" })).statusCode, 200);
    console.log("misconfiguration and recovery passed");
}
finally {
    await stop();
    provider?.close();
    rmSync(directory, { recursive: true, force: true });
}
