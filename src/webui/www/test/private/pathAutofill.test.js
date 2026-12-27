/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  qBittorrent contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

import { afterEach, beforeEach, expect, test, vi } from "vitest";

import "../../private/scripts/pathAutofill.js";

const flushPromises = () => new Promise((resolve) => setTimeout(resolve, 0));

const createInput = (id, className) => {
    const input = document.createElement("input");
    input.type = "text";
    input.id = id;
    input.className = className;
    document.body.appendChild(input);
    window.qBittorrent.pathAutofill.attachPathAutofill();
    return input;
};

const triggerInput = async (input, value) => {
    input.value = value;
    input.dispatchEvent(new Event("input"));
    await flushPromises();
};

const getSuggestions = (input) => {
    const datalist = document.getElementById(`${input.id}Suggestions`);
    if (datalist === null)
        return [];
    return Array.from(datalist.querySelectorAll("option"), (option) => option.value);
};

beforeEach(() => {
    document.body.innerHTML = "";
    vi.stubGlobal("fetch", vi.fn());
});

afterEach(() => {
    vi.unstubAllGlobals();
});

test("Requests parent directory once and filters suggestions case-insensitively", async () => {
    fetch.mockResolvedValue({
        ok: true,
        json: () => Promise.resolve(["/home/foo/bar", "/home/foo/BaT", "/home/foo/baz", "/home/foo/other"])
    });

    const input = createInput("setLocation", "pathDirectory");
    input.dispatchEvent(new Event("focus"));

    await triggerInput(input, "/home/foo/");
    expect(fetch).toHaveBeenCalledTimes(1);
    expect(fetch).toHaveBeenLastCalledWith(
        "api/v2/app/getDirectoryContent?dirPath=%2Fhome%2Ffoo%2F&mode=dirs", { method: "GET", cache: "no-store" }
    );
    expect(getSuggestions(input)).toStrictEqual([
        "/home/foo/bar",
        "/home/foo/BaT",
        "/home/foo/baz",
        "/home/foo/other"
    ]);

    await triggerInput(input, "/home/foo/b");
    expect(fetch).toHaveBeenCalledTimes(1);
    expect(getSuggestions(input)).toStrictEqual([
        "/home/foo/bar",
        "/home/foo/BaT",
        "/home/foo/baz"
    ]);

    await triggerInput(input, "/home/foo/missing");
    expect(fetch).toHaveBeenCalledTimes(1);
    expect(getSuggestions(input)).toStrictEqual([]);
});

test("Shares in-flight request while typing in the same parent directory", async () => {
    let resolveRequest;
    fetch.mockReturnValueOnce(new Promise((resolve) => { resolveRequest = resolve; }));

    const input = createInput("inFlightInput", "pathDirectory");
    input.dispatchEvent(new Event("focus"));

    input.value = "/movies/a";
    input.dispatchEvent(new Event("input"));
    input.value = "/movies/al";
    input.dispatchEvent(new Event("input"));

    expect(fetch).toHaveBeenCalledTimes(1);
    resolveRequest({
        ok: true,
        json: () => Promise.resolve(["/movies/alpha", "/movies/avatar"])
    });
    await flushPromises();

    expect(getSuggestions(input)).toStrictEqual(["/movies/alpha"]);
});

test("Handles Windows separators and encodes special characters", async () => {
    fetch.mockResolvedValue({
        ok: true,
        json: () => Promise.resolve(["C:\\Shows #1\\Season 1", "C:\\Shows #1\\Extras"])
    });

    const input = createInput("winLocation", "pathDirectory");
    input.dispatchEvent(new Event("focus"));

    await triggerInput(input, "C:\\Shows #1\\se");
    expect(fetch).toHaveBeenCalledTimes(1);
    expect(fetch).toHaveBeenLastCalledWith(
        "api/v2/app/getDirectoryContent?dirPath=C%3A%5CShows%20%231%5C&mode=dirs", { method: "GET", cache: "no-store" }
    );
    expect(getSuggestions(input)).toStrictEqual(["C:\\Shows #1\\Season 1"]);
});

test("Clears suggestions and caches empty result on non-OK responses", async () => {
    fetch.mockResolvedValue({
        ok: false,
        status: 404
    });

    const input = createInput("missingDir", "pathDirectory");
    input.dispatchEvent(new Event("focus"));

    await triggerInput(input, "/nope/a");
    await triggerInput(input, "/nope/ab");
    expect(fetch).toHaveBeenCalledTimes(1);
    expect(getSuggestions(input)).toStrictEqual([]);

    await triggerInput(input, "relative");
    expect(fetch).toHaveBeenCalledTimes(1);
    expect(getSuggestions(input)).toStrictEqual([]);

    await triggerInput(input, "");
    expect(fetch).toHaveBeenCalledTimes(1);
    expect(getSuggestions(input)).toStrictEqual([]);
});

test("Refreshes directory cache when input regains focus", async () => {
    fetch
        .mockResolvedValueOnce({
            ok: true,
            json: () => Promise.resolve(["/data/old"])
        })
        .mockResolvedValueOnce({
            ok: true,
            json: () => Promise.resolve(["/data/old", "/data/new"])
        });

    const input = createInput("focusRefresh", "pathDirectory");
    input.dispatchEvent(new Event("focus"));
    await triggerInput(input, "/data/");
    expect(getSuggestions(input)).toStrictEqual(["/data/old"]);

    input.dispatchEvent(new Event("focus"));
    await triggerInput(input, "/data/");
    expect(fetch).toHaveBeenCalledTimes(2);
    expect(getSuggestions(input)).toStrictEqual(["/data/old", "/data/new"]);
});

test("Ignores stale responses that resolve out of order", async () => {
    let resolveFirst;
    let resolveSecond;
    const firstPromise = new Promise((resolve) => { resolveFirst = resolve; });
    const secondPromise = new Promise((resolve) => { resolveSecond = resolve; });

    fetch
        .mockReturnValueOnce(firstPromise)
        .mockReturnValueOnce(secondPromise);

    const input = createInput("raceInput", "pathDirectory");
    input.dispatchEvent(new Event("focus"));

    input.value = "/first/";
    input.dispatchEvent(new Event("input"));
    input.value = "/second/";
    input.dispatchEvent(new Event("input"));

    resolveSecond({
        ok: true,
        json: () => Promise.resolve(["/second/good"])
    });
    await flushPromises();
    expect(getSuggestions(input)).toStrictEqual(["/second/good"]);

    resolveFirst({
        ok: true,
        json: () => Promise.resolve(["/first/stale"])
    });
    await flushPromises();
    expect(getSuggestions(input)).toStrictEqual(["/second/good"]);
});

test("Caches dirs and all modes separately", async () => {
    fetch
        .mockResolvedValueOnce({
            ok: true,
            json: () => Promise.resolve(["/shared/folder"])
        })
        .mockResolvedValueOnce({
            ok: true,
            json: () => Promise.resolve(["/shared/folder", "/shared/file.txt"])
        });

    const dirInput = createInput("dirModeInput", "pathDirectory");
    const fileInput = createInput("fileModeInput", "pathFile");
    dirInput.dispatchEvent(new Event("focus"));

    await triggerInput(dirInput, "/shared/");
    await triggerInput(fileInput, "/shared/");

    expect(fetch).toHaveBeenCalledTimes(2);
    expect(getSuggestions(dirInput)).toStrictEqual(["/shared/folder"]);
    expect(getSuggestions(fileInput)).toStrictEqual(["/shared/folder", "/shared/file.txt"]);
});
