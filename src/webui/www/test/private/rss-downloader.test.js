/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Muhammad Hassan Raza <raihassanraza10@gmail.com>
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
import { readFileSync } from "node:fs";

import "../../private/scripts/client-data.js";
import "../../private/scripts/contextmenu.js";
import "../../private/scripts/localpreferences.js";
import "../../private/scripts/misc.js";
import "../../private/scripts/dynamicTable.js";
import "../../private/scripts/share-limits.js";

// provided by MooTools, which isn't loaded here
Array.prototype.contains ??= Array.prototype.includes;
Array.prototype.erase ??= function(item) {
    const index = this.indexOf(item);
    if (index >= 0)
        this.splice(index, 1);
    return this;
};

const view = new DOMParser().parseFromString(readFileSync("private/views/rssDownloader.html", "utf8"), "text/html");
const viewScript = view.querySelector("script").textContent;

const feedURL = "http://localhost/feed";
const createRule = (values = {}, torrentParams = {}) => ({
    enabled: true,
    useRegex: false,
    mustContain: "",
    mustNotContain: "",
    episodeFilter: "",
    smartFilter: false,
    ignoreDays: 0,
    lastMatch: "",
    affectedFeeds: [],
    torrentParams: { category: "", tags: [], save_path: "", ...torrentParams },
    ...values
});

const element = (id) => document.getElementById(id);
const savedRules = [];

const openDialog = async (rules) => {
    const responses = {
        "api/v2/rss/items": { feed: { uid: "1", url: feedURL } },
        "api/v2/rss/rules": rules,
        "api/v2/rss/matchingArticles": {}
    };
    vi.stubGlobal("fetch", vi.fn((url, options) => {
        const path = url.toString().replace(window.location.origin, "").replace(/^\//, "").split("?")[0];
        if (path === "api/v2/rss/setRule")
            savedRules.push([options.body.get("ruleName"), JSON.parse(options.body.get("ruleDef"))]);
        return Promise.resolve({ ok: true, json: () => Promise.resolve(structuredClone(responses[path])) });
    }));

    document.body.innerHTML = view.body.innerHTML;
    delete window.qBittorrent.RssDownloader;
    new Function(viewScript)();
    await vi.waitFor(() => expect(window.qBittorrent.RssDownloader.rssDownloaderRulesTable.rows.size).toBe(Object.keys(rules).length));
};

const clickRule = (name, modifiers = {}) => {
    const table = window.qBittorrent.RssDownloader.rssDownloaderRulesTable;
    const row = [...table.getTrs()].find((tr) => tr.textContent.includes(name));
    row.dispatchEvent(new MouseEvent("click", { bubbles: true, ...modifiers }));
};

// inline event handlers don't run here
const saveRule = () => {
    expect(element("saveButton").disabled).toBe(false);
    window.qBittorrent.RssDownloader.saveSettings();
};

beforeEach(() => {
    localStorage.clear();
    savedRules.length = 0;
    // there is no layout here, so pretend that the tables have room for their rows
    vi.spyOn(HTMLElement.prototype, "offsetHeight", "get").mockReturnValue(100);
    window.qBittorrent.Cache = { preferences: { get: () => ({}) } };
    window.qBittorrent.Client = { categoryMap: new Map(["default", "Movies"].map((name) => [name, {}])) };
});

afterEach(() => {
    vi.restoreAllMocks();
    vi.unstubAllGlobals();
});

test("Test a rule can't be saved over another one", async () => {
    await openDialog({ A: createRule({ mustContain: "a" }), B: createRule({ mustContain: "b" }), C: createRule({ mustContain: "c" }) });

    clickRule("A");
    expect(element("mustContainText").value).toBe("a");

    clickRule("B", { shiftKey: true });
    expect(element("mustContainText").value).toBe("");
    expect(element("saveButton").disabled).toBe(true);

    clickRule("A", { ctrlKey: true });
    expect(element("mustContainText").value).toBe("b");
    saveRule();
    expect(savedRules.length).toBe(1);
    expect(savedRules[0][0]).toBe("B");
    expect(savedRules[0][1].mustContain).toBe("b");

    clickRule("B", { ctrlKey: true });
    expect(element("saveButton").disabled).toBe(true);
});

test("Test saving a rule keeps what the dialog can't show", async () => {
    const affectedFeeds = ["http://localhost/unsubscribed", feedURL];
    await openDialog({ A: createRule({ affectedFeeds: affectedFeeds }, { category: "Gone" }), B: createRule() });

    clickRule("A");
    saveRule();
    expect(savedRules[0][1].affectedFeeds).toStrictEqual(affectedFeeds);
    expect(savedRules[0][1].torrentParams.category).toBe("Gone");

    clickRule("B");
    expect([...element("assignCategoryCombobox").options].map((option) => option.value)).toStrictEqual(["", "default", "Movies"]);
    saveRule();
    expect(savedRules[1][1].affectedFeeds).toStrictEqual([]);
    expect(savedRules[1][1].torrentParams.category).toBe("");
});

test("Test share limits are saved to the rule that is being edited", async () => {
    const shareLimits = {
        ratio_limit: 0.004,
        seeding_time_limit: -1,
        inactive_seeding_time_limit: 10000000,
        min_seed_count_limit: 0,
        share_limits_mode: "MatchAll",
        share_limit_action: "RemoveWithContent"
    };
    await openDialog({ A: createRule({}, shareLimits), B: createRule() });

    clickRule("A");
    saveRule();
    expect(savedRules[0][1].torrentParams).toMatchObject(shareLimits);

    clickRule("B");
    saveRule();
    expect(savedRules[1][1].torrentParams).toMatchObject({
        ratio_limit: -2,
        seeding_time_limit: -2,
        inactive_seeding_time_limit: -2,
        min_seed_count_limit: -2,
        share_limits_mode: "Default",
        share_limit_action: "Default"
    });
});
