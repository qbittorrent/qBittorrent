/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2024  Paweł Kotiuk <kotiuk@zohomail.eu>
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
 * link this program with the OpenSSL project"s "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

"use strict";

/*
File implementing auto-fill for the path input field in the path dialogs.
*/

window.qBittorrent ??= {};
window.qBittorrent.pathAutofill ??= (() => {
    const exports = () => {
        return {
            attachPathAutofill: attachPathAutofill
        };
    };

    const MAX_SUGGESTIONS = 25;
    const directoryCache = new Map();
    const latestRequestIds = new WeakMap();

    const splitPath = (partialPath) => {
        const lastSlash = Math.max(partialPath.lastIndexOf("/"), partialPath.lastIndexOf("\\"));
        if (lastSlash === -1)
            return null;

        return {
            dirPath: partialPath.slice(0, lastSlash + 1),
            prefix: partialPath.slice(lastSlash + 1)
        };
    };

    const entryName = (entry) => {
        const lastSlash = Math.max(entry.lastIndexOf("/"), entry.lastIndexOf("\\"));
        return (lastSlash === -1) ? entry : entry.slice(lastSlash + 1);
    };

    const filterEntries = (entries, prefix) => {
        if (prefix === "")
            return entries;

        const lowerPrefix = prefix.toLowerCase();
        return entries.filter((entry) => entryName(entry).toLowerCase().startsWith(lowerPrefix));
    };

    const fetchDirectoryEntries = (dirPath, mode) => {
        const cacheKey = `${mode}\0${dirPath}`;
        const cached = directoryCache.get(cacheKey);
        if (cached !== undefined)
            return cached;

        const url = `api/v2/app/getDirectoryContent?dirPath=${encodeURIComponent(dirPath)}&mode=${encodeURIComponent(mode)}`;
        const request = fetch(url, {
                method: "GET",
                cache: "no-store"
            })
            .then((response) => {
                if (!response.ok)
                    return [];
                return response.json();
            })
            .then((entries) => Array.isArray(entries) ? entries : [])
            .catch((error) => {
                if (directoryCache.get(cacheKey) === request)
                    directoryCache.delete(cacheKey);
                throw error;
            });

        directoryCache.set(cacheKey, request);
        return request;
    };

    const showInputSuggestions = (inputElement, names) => {
        const datalist = document.createElement("datalist");
        datalist.id = `${inputElement.id}Suggestions`;

        const fragment = document.createDocumentFragment();
        for (const name of names.slice(0, MAX_SUGGESTIONS)) {
            const option = document.createElement("option");
            option.value = name;
            fragment.appendChild(option);
        }
        datalist.appendChild(fragment);

        const oldDatalist = document.getElementById(`${inputElement.id}Suggestions`);
        if (oldDatalist !== null) {
            oldDatalist.replaceWith(datalist);
        }
        else {
            inputElement.appendChild(datalist);
            inputElement.setAttribute("list", datalist.id);
        }
    };

    const showPathSuggestions = (element, mode) => {
        const requestId = (latestRequestIds.get(element) ?? 0) + 1;
        latestRequestIds.set(element, requestId);

        const partialPath = element.value;
        if (partialPath === "") {
            showInputSuggestions(element, []);
            return;
        }

        const parts = splitPath(partialPath);
        if (parts === null) {
            showInputSuggestions(element, []);
            return;
        }

        fetchDirectoryEntries(parts.dirPath, mode)
            .then((entries) => {
                if (latestRequestIds.get(element) !== requestId)
                    return;

                showInputSuggestions(element, filterEntries(entries, parts.prefix));
            })
            .catch(() => {});
    };

    const attachPathAutofill = () => {
        const attach = (selector, mode) => {
            const inputs = document.querySelectorAll(`${selector}:not(.pathAutoFillInitialized)`);
            for (const input of inputs) {
                input.addEventListener("focus", (event) => { directoryCache.clear(); });
                input.addEventListener("input", (event) => { showPathSuggestions(event.currentTarget, mode); });
                input.classList.add("pathAutoFillInitialized");
            }
        };

        attach(".pathDirectory", "dirs");
        attach(".pathFile", "all");
    };

    return exports();
})();
Object.freeze(window.qBittorrent.pathAutofill);
