/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Thomas Piccirello <thomas@piccirello.com>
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

import { beforeEach, expect, test, vi } from "vitest";

import "../../private/scripts/client-data.js";
import "../../private/scripts/contextmenu.js";
import "../../private/scripts/file-tree.js";
import "../../private/scripts/filesystem.js";
import "../../private/scripts/localpreferences.js";
import "../../private/scripts/misc.js";
import "../../private/scripts/dynamicTable.js";
import "../../private/scripts/torrent-content.js";

const { BulkRenameTorrentFilesTable, TorrentFilesTable } = window.qBittorrent.DynamicTable;
const { FileNode, FilePriority, FolderNode, TriState } = window.qBittorrent.FileTree;

const tableId = "torrentFilesTableDiv";
const headerId = "torrentFilesTableFixedHeaderDiv";

const createFiles = (...names) => {
    return names.map(name => ({ name: name, size: 100, progress: 0.5, priority: FilePriority.Normal, availability: 1 }));
};

const getNodeByPath = (table, path) => {
    return table.getFileTreeArray().find(node => node.path === path);
};

const selectPaths = (table, ...paths) => {
    table.reselectRows(paths.map(path => getNodeByPath(table, path).rowId.toString()));
};

const clickMenuItem = (action) => {
    document.querySelector(`#torrentFilesMenu a[href="#${action}"]`).click();
};

// provided by MooTools, which isn't loaded here
HTMLElement.prototype.makeResizable = () => {};

beforeEach(() => {
    localStorage.clear();
    document.body.innerHTML = `
        <input type="text" id="torrentFilesFilterInput">
        <ul id="torrentFilesMenu">
            <li><a href="#FilePrioIgnore"></a></li>
            <li><a href="#FilePrioHigh"></a></li>
        </ul>
        <div id="${tableId}">
            <div id="${headerId}"><table><thead><tr></tr></thead></table></div>
            <table><tbody></tbody></table>
        </div>`;
});

test("Test changing the priority of many files renders the table once", () => {
    const onPriorityChanged = vi.fn();
    const table = window.qBittorrent.TorrentContent.init(tableId, TorrentFilesTable, onPriorityChanged);
    window.qBittorrent.TorrentContent.updateData(createFiles("root/a/1", "root/a/2", "root/b/3", "root/b/4"));
    selectPaths(table, "root/a/1", "root/a/2", "root/b/3");

    const rerender = vi.spyOn(table, "rerender");
    clickMenuItem("FilePrioHigh");

    expect(rerender).toHaveBeenCalledTimes(1);
    expect(onPriorityChanged).toHaveBeenCalledTimes(1);
    expect(onPriorityChanged).toHaveBeenCalledWith([0, 1, 2], FilePriority.High);
});

test("Test changing file priorities updates every parent folder", () => {
    const table = window.qBittorrent.TorrentContent.init(tableId, TorrentFilesTable);
    const files = createFiles("root/a/1", "root/a/2", "root/b/c/3", "root/b/c/4");
    files[2].progress = 1;
    window.qBittorrent.TorrentContent.updateData(files);
    selectPaths(table, "root/a", "root/b/c/4");

    clickMenuItem("FilePrioIgnore");

    const { Mixed, Ignored } = FilePriority;
    const { Partial, Unchecked } = TriState;
    expect(getNodeByPath(table, "root/a/1")).toMatchObject({ priority: Ignored, checked: Unchecked, remaining: 0 });
    expect(getNodeByPath(table, "root/a")).toMatchObject({ priority: Ignored, checked: Unchecked, remaining: 0 });
    for (const path of ["root/b/c", "root/b", "root"])
        expect(getNodeByPath(table, path)).toMatchObject({ priority: Mixed, checked: Partial, remaining: 0, progress: 100 });
});

test("Test clearing the files table", async () => {
    const table = window.qBittorrent.TorrentContent.init(tableId, TorrentFilesTable);
    window.qBittorrent.TorrentContent.updateData(createFiles("root/1", "root/2"));
    expect(table.table.style.height).not.toBe("0px");

    table.clear();

    // the table is rerendered on the next frame
    await vi.waitFor(() => expect(table.table.style.height).toBe("0px"));
    expect(() => table.setSortedColumn("size")).not.toThrow();
});

test("Test files table doesn't reuse rows from before it was cleared", () => {
    const createTree = (...names) => {
        const root = new FolderNode();
        for (const [i, name] of names.entries()) {
            const file = new FileNode();
            file.rowId = i;
            file.name = name;
            file.original = name;
            file.root = root;
            root.addChild(file);
        }
        return root;
    };

    const table = new BulkRenameTorrentFilesTable();
    table.setup(tableId, headerId, null);
    table.setSortedColumn("original");

    const getDisplayedNames = () => table.getFilteredAndSortedRows().map(row => table.getNode(row.rowId).original);

    table.populateTable(createTree("a", "b"));
    expect(getDisplayedNames()).toEqual(["a", "b"]);

    table.clear();
    table.populateTable(createTree("b", "a"));
    expect(getDisplayedNames()).toEqual(["a", "b"]);
});
