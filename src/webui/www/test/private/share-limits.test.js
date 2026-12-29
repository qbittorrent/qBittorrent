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

import { beforeEach, describe, expect, test } from "vitest";
import { readFileSync } from "node:fs";

import "../../private/scripts/share-limits.js";

const { ShareLimitsEditor } = window.qBittorrent.ShareLimits;

const UseDefaultLimit = -2;
const NoLimit = -1;

const preferences = {
    max_ratio: 1.5,
    max_seeding_time: -1,
    max_inactive_seeding_time: 30,
    min_seed_count: 3,
    share_limits_mode: "MatchAny",
    max_ratio_act: 3
};
const categoryMap = new Map([
    ["Movies", { ratioLimit: 2, seedingTimeLimit: 120, inactiveSeedingTimeLimit: UseDefaultLimit, shareLimitsMode: "MatchAll", shareLimitAction: "Default" }],
    ["Movies/Old", { ratioLimit: NoLimit, seedingTimeLimit: UseDefaultLimit, shareLimitsMode: "Default", shareLimitAction: "Stop" }]
]);
window.qBittorrent.Cache = { preferences: { get: () => preferences } };
window.qBittorrent.Client = { categoryMap: categoryMap };

const dialogs = [
    { file: "newcategory.html", idPrefix: "category" },
    { file: "views/rssDownloader.html", idPrefix: "rule" }
];

describe.each(dialogs)("Share limits in $file", ({ file, idPrefix }) => {
    const element = (id) => document.getElementById(`${idPrefix}${id}`);
    const setMode = (id, mode) => {
        element(`${id}Mode`).value = mode;
        element(`${id}Mode`).dispatchEvent(new Event("change"));
    };
    let editor;

    beforeEach(() => {
        const html = readFileSync(`private/${file}`, "utf8").replace(/QBT_TR_HTML\((.+?)\)QBT_TR\[CONTEXT=\w+\]/g, "$1");
        document.body.innerHTML = new DOMParser().parseFromString(html, "text/html").body.innerHTML;
        editor = new ShareLimitsEditor(idPrefix);
        editor.setInheritedCategory("");
    });

    test("Test limits are returned unchanged", () => {
        const limits = {
            ratioLimit: 0.004,
            seedingTimeLimit: NoLimit,
            inactiveSeedingTimeLimit: UseDefaultLimit,
            minSeedCountLimit: 0,
            shareLimitsMode: "MatchAll",
            shareLimitAction: "RemoveWithContent"
        };
        editor.setLimits(limits);
        expect(editor.isValid()).toBe(true);
        expect(editor.getLimits()).toStrictEqual(limits);
    });

    test("Test unset limits show the value that is inherited", () => {
        editor.setLimits({});
        expect(element("RatioLimit").value).toBe("1.50");
        expect(element("SeedingTimeLimit").value).toBe("");
        expect(element("ShareLimitAction").options[0].text).toContain("Default (Remove torrent and its content");

        editor.setInheritedCategory("Movies/Old/1999");
        expect(element("RatioLimit").value).toBe("");
        expect(element("SeedingTimeLimit").value).toBe("120");
        expect(element("InactiveSeedingTimeLimit").value).toBe("30");
        expect(element("MinSeedCountLimit").value).toBe("3");
        expect(element("ShareLimitsMode").options[0].text).toContain("From category (Match all the limits");
        expect(element("ShareLimitAction").options[0].text).toContain("From category (Stop torrent");
    });

    test("Test a custom value is only remembered for the current limits", () => {
        editor.setLimits({ ratioLimit: 7 });
        setMode("RatioLimit", "unlimited");
        setMode("RatioLimit", "custom");
        expect(element("RatioLimit").value).toBe("7");

        editor.setLimits({});
        setMode("RatioLimit", "custom");
        expect(element("RatioLimit").value).toBe("1.00");
    });

    test.each(["", "-1", "1.5"])("Test '%s' is rejected as seeding time", (value) => {
        setMode("SeedingTimeLimit", "custom");
        expect(editor.isValid()).toBe(true);
        element("SeedingTimeLimit").value = value;
        expect(editor.isValid()).toBe(false);
    });
});
