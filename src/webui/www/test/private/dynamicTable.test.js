/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2027  Small-tailqwq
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
import "../../private/scripts/localpreferences.js";
import "../../private/scripts/misc.js";
import "../../private/scripts/dynamicTable.js";

const { TorrentsTable } = window.qBittorrent.DynamicTable;

let table;
beforeEach(() => {
    localStorage.clear();
    document.body.innerHTML = `
        <div id="transfers">
            <div id="header"><table><thead><tr></tr></thead></table></div>
            <table><tbody></tbody></table>
        </div>`;
    table = new TorrentsTable();
    // Leave header resizing and menus (MooTools) out of the renderer tests.
    table.setupHeaderEvents = () => {};
    table.setupHeaderMenu = () => {};
    table.setup("transfers", "header", null);
    table.renderedHeight = 220;
    table.isRowSelected = () => false;
    table.getFilteredAndSortedRows = () => [...table.rows.values()];
});

const cell = (name, index = 0) => {
    return table.getRowCells(table.getTrs()[index])[table.getColumnPos(name)];
};

test("Only update affected torrent cells, including dependent columns", () => {
    table.updateRowData({ rowId: "a", name: "first", num_seeds: 1, num_complete: 2, private: true, super_seeding: false, has_metadata: false });
    table.updateRowData({ rowId: "b", name: "second" });
    table.updateTable();
    const updateName = vi.spyOn(table.columns["name"], "updateTd");
    const oldPrivate = cell("private").textContent;
    const oldSuperSeeding = cell("super_seeding").textContent;

    table.updateRowData({ rowId: "a", num_complete: 3 });
    table.updateRowData({ rowId: "a", has_metadata: true });
    table.updateTable();

    expect(updateName).not.toHaveBeenCalled();
    expect(cell("num_seeds").textContent).toBe("1 (3)");
    expect(cell("private").textContent).not.toBe(oldPrivate);
    expect(cell("super_seeding").textContent).not.toBe(oldSuperSeeding);

    table.updateTable(true);
    expect(updateName).toHaveBeenCalledTimes(2);
});

test("Apply changes when a hidden table becomes visible and keep unchanged text nodes", () => {
    table.updateRowData({ rowId: "a", name: "first", category: "old" });
    table.updateTable();
    const name = cell("name").firstElementChild.firstChild;

    table.renderedHeight = 0;
    table.updateRowData({ rowId: "a", category: "new" });
    table.updateTable();
    table.updateRowData({ rowId: "a", tags: "test" });
    table.renderedHeight = 220;
    table.updateTable();

    expect(cell("name").firstElementChild.firstChild).toBe(name);
    expect(cell("category").textContent).toBe("new");
    expect(cell("tags").textContent).toBe("test");
});

test("Reuse cells on a small scroll and apply offscreen updates when scrolling back", async () => {
    const scrollTo = async (top) => {
        table.dynamicTableDiv.scrollTop = top;
        table.dynamicTableDiv.dispatchEvent(new Event("scroll"));
        await new Promise(resolve => requestAnimationFrame(resolve));
    };

    for (let i = 0; i < 86; ++i)
        table.updateRowData({ rowId: i, name: `row ${i}` });
    table.updateTable();
    const first = cell("name").firstElementChild.firstChild;
    await scrollTo(1);
    expect(cell("name").firstElementChild.firstChild).toBe(first);

    await scrollTo(50 * table.rowHeight);
    expect(cell("name").textContent).toBe("row 30");

    table.updateRowData({ rowId: 0, name: "updated" });
    table.updateTable();
    await scrollTo(0);
    expect(cell("name").textContent).toBe("updated");
});

test("Repopulate recycled rows after reordering and filtering", () => {
    table.updateRowData({ rowId: "a", name: "first" });
    table.updateRowData({ rowId: "b", name: "second" });
    table.updateTable();
    const rows = [...table.rows.values()];

    table.getFilteredAndSortedRows = () => [rows[1], rows[0]];
    table.updateTable();
    expect(cell("name").textContent).toBe("second");
    expect(cell("name", 1).textContent).toBe("first");

    table.getFilteredAndSortedRows = () => [rows[1]];
    table.updateTable();
    expect(cell("name").textContent).toBe("second");

    table.getFilteredAndSortedRows = () => rows;
    table.updateTable();
    expect(cell("name").textContent).toBe("first");
    expect(cell("name", 1).textContent).toBe("second");
});

test.each(["clear", "removeRow"])("Clear stale cells when the same ID returns before the next frame after %s", (action) => {
    table.updateRowData({ rowId: "a", name: "first", category: "old", tags: "old" });
    table.updateTable();

    // No rows are selected and the test does not load MooTools.
    table.selectedRows.erase = () => {};
    table[action]("a");
    table.updateRowData({ rowId: "a", name: "new" });
    table.updateTable(false);

    expect(cell("name").textContent).toBe("new");
    expect(cell("category").textContent).toBe("");
    expect(cell("category").title).toBe("");
    expect(cell("tags").textContent).toBe("");
});

test("Keep the text node when a new ratio rounds to the same string", () => {
    table.updateRowData({ rowId: "a", ratio: 1.001 });
    table.updateTable();
    const text = cell("ratio").firstChild;
    expect(text).not.toBeNull();
    table.updateRowData({ rowId: "a", ratio: 1.002 });
    table.updateTable();
    expect(cell("ratio").firstChild).toBe(text);
});

test("Update Last Activity only when visible and the displayed time changes", () => {
    const now = Date.now();
    const clock = vi.spyOn(Date, "now").mockReturnValue(now);
    try {
        const update = vi.spyOn(table.columns["last_activity"], "updateTd");
        table.updateRowData({ rowId: "a", last_activity: Math.floor(now / 1000) - 30 });
        table.updateTable();
        table.updateTable();
        expect(update).not.toHaveBeenCalled();
        table.showColumn("last_activity", true);
        expect(update).toHaveBeenCalledOnce();
        const previous = cell("last_activity").firstChild;

        table.updateTable();
        expect(cell("last_activity").firstChild).toBe(previous);

        clock.mockReturnValue(now + 3600000);
        table.updateTable();
        expect(cell("last_activity").textContent).not.toBe(previous.textContent);

        table.updateRowData({ rowId: "a", last_activity: 0 });
        table.updateTable();
        const infinity = cell("last_activity").firstChild;
        expect(infinity.textContent).toBe("∞");
        table.updateTable();
        expect(cell("last_activity").firstChild).toBe(infinity);
    }
    finally {
        clock.mockRestore();
    }
});
