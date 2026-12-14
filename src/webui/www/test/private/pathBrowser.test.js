/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  MiChAeLoKGB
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

import { expect, test } from "vitest";

import "../../private/scripts/pathBrowser.js";

test("Test parsePath() with POSIX paths", () => {
    const parsePath = window.qBittorrent.PathBrowser.parsePath;

    expect(parsePath("/")).toStrictEqual({ root: "/", separator: "/", names: [] });
    expect(parsePath("/data/anime")).toStrictEqual({ root: "/", separator: "/", names: ["data", "anime"] });
    expect(parsePath("/data/anime/")).toStrictEqual({ root: "/", separator: "/", names: ["data", "anime"] });
    expect(parsePath("//data///anime")).toStrictEqual({ root: "/", separator: "/", names: ["data", "anime"] });
    expect(parsePath("/data/./anime/../movies")).toStrictEqual({ root: "/", separator: "/", names: ["data", "movies"] });
    expect(parsePath("/..")).toStrictEqual({ root: "/", separator: "/", names: [] });
    // backslash is a valid character in POSIX names
    expect(parsePath("/data/a\\b")).toStrictEqual({ root: "/", separator: "/", names: ["data", "a\\b"] });

    expect(parsePath("")).toBeNull();
    expect(parsePath("data/anime")).toBeNull();
    expect(parsePath("~/data")).toBeNull();
});

test("Test parsePath() with Windows paths", () => {
    const parsePath = window.qBittorrent.PathBrowser.parsePath;

    expect(parsePath("C:")).toStrictEqual({ root: "C:\\", separator: "\\", names: [] });
    expect(parsePath("c:\\")).toStrictEqual({ root: "C:\\", separator: "\\", names: [] });
    expect(parsePath("C:\\Users\\Downloads\\")).toStrictEqual({ root: "C:\\", separator: "\\", names: ["Users", "Downloads"] });
    expect(parsePath("C:/Users/Downloads")).toStrictEqual({ root: "C:/", separator: "/", names: ["Users", "Downloads"] });
    expect(parsePath("C:\\Users/Downloads")).toStrictEqual({ root: "C:\\", separator: "\\", names: ["Users", "Downloads"] });
    expect(parsePath("\\\\server\\share\\movies")).toStrictEqual({ root: "\\\\server\\share\\", separator: "\\", names: ["movies"] });
    expect(parsePath("\\\\server\\share")).toStrictEqual({ root: "\\\\server\\share\\", separator: "\\", names: [] });

    expect(parsePath("C:Users")).toBeNull();
});

test("Test buildPath()", () => {
    const { parsePath, buildPath } = window.qBittorrent.PathBrowser;

    expect(buildPath(parsePath("/"))).toBe("/");
    expect(buildPath(parsePath("/data/anime/"))).toBe("/data/anime");
    expect(buildPath(parsePath("/data/anime"), 1)).toBe("/data");
    expect(buildPath(parsePath("/data/anime"), 0)).toBe("/");
    expect(buildPath(parsePath("C:\\Users\\Downloads"))).toBe("C:\\Users\\Downloads");
    expect(buildPath(parsePath("C:\\Users\\Downloads"), 0)).toBe("C:\\");
    expect(buildPath(parsePath("\\\\server\\share\\movies"))).toBe("\\\\server\\share\\movies");
});
