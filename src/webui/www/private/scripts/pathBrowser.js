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

"use strict";

/*
File implementing a folder browser dialog for the path input fields.
*/

window.qBittorrent ??= {};
window.qBittorrent.PathBrowser ??= (() => {
    const exports = () => {
        return {
            attachPathBrowser: attachPathBrowser,
            open: open,
            choose: choose,
            parsePath: parsePath,
            buildPath: buildPath,
            fetchDirectoryContent: fetchDirectoryContent
        };
    };

    const windowId = "pathBrowserPage";
    let pendingCallback = null;

    // Returns `null` for a path that is not absolute.
    // Windows paths accept both separators.
    // POSIX paths are split on `/` only, because `\` is valid in a POSIX name.
    const parsePath = (path) => {
        let root;
        let separator;
        let rest;

        const drive = path.match(/^([a-z]:)(?:[/\\]|$)/i);
        const unc = path.match(/^\\\\([^/\\]+)[/\\]+([^/\\]+)(?:[/\\]|$)/);
        if (drive !== null) {
            separator = path.includes("/") && !path.includes("\\") ? "/" : "\\";
            root = `${drive[1].toUpperCase()}${separator}`;
            rest = path.slice(drive[0].length).split(/[/\\]/);
        }
        else if (unc !== null) {
            separator = "\\";
            root = `\\\\${unc[1]}\\${unc[2]}\\`;
            rest = path.slice(unc[0].length).split(/[/\\]/);
        }
        else if (path.startsWith("/")) {
            separator = "/";
            root = "/";
            rest = path.split("/");
        }
        else {
            return null;
        }

        const names = [];
        for (const name of rest) {
            if ((name === "") || (name === "."))
                continue;
            if (name === "..")
                names.pop();
            else
                names.push(name);
        }

        return { root: root, separator: separator, names: names };
    };

    const buildPath = (parsedPath, count = parsedPath.names.length) => {
        return parsedPath.root + parsedPath.names.slice(0, count).join(parsedPath.separator);
    };

    // `entries` is `null` if the request fails, otherwise a list of `{ name, type }` with type "dir" or "file".
    const fetchDirectoryContent = async (dirPath, mode) => {
        const url = new URL("api/v2/app/getDirectoryContent", window.location);
        url.search = new URLSearchParams({
            dirPath: dirPath,
            mode: mode,
            withMetadata: true
        });

        const response = await fetch(url, {
            method: "GET",
            cache: "no-store"
        });
        if (!response.ok)
            return { status: response.status, entries: null };

        const entries = await response.json();
        return { status: response.status, entries: entries };
    };

    // The dialog is created in the main window, so that it also covers iframe dialogs.
    const open = ({ path, mode, onSelect }) => {
        const host = window.parent.qBittorrent?.PathBrowser;
        if ((host !== undefined) && (host !== window.qBittorrent.PathBrowser)) {
            host.open({ path: path, mode: mode, onSelect: onSelect });
            return;
        }

        if (MochaUI.Windows.instances[windowId] !== undefined)
            return;

        pendingCallback = onSelect;

        new MochaUI.Modal({
            ...window.qBittorrent.Dialog.baseModalOptions,
            id: windowId,
            title: (mode === "dirs")
                ? "QBT_TR_JS(Choose a folder)QBT_TR[CONTEXT=PathBrowser]"
                : "QBT_TR_JS(Choose a file or folder)QBT_TR[CONTEXT=PathBrowser]",
            contentURL: "views/pathbrowser.html?v=${CACHEID}",
            data: {
                path: path,
                mode: mode
            },
            width: Math.min(560, window.innerWidth - 20),
            height: Math.min(420, window.innerHeight - 75),
            padding: {
                top: 10,
                right: 10,
                bottom: 10,
                left: 10
            },
            onCloseComplete: () => {
                pendingCallback = null;
                // This replaces the handler of `baseModalOptions`, which hides the overlay.
                document.getElementById("modalOverlay").style.display = "none";
            }
        });
    };

    // Called by the dialog when the user picks a path
    const choose = (path) => {
        const callback = pendingCallback;
        pendingCallback = null;
        if (callback !== null)
            callback(path);
    };

    const createBrowseButton = (input, mode) => {
        const button = document.createElement("button");
        button.type = "button";
        button.className = "pathBrowseButton";
        button.title = "QBT_TR_JS(Browse...)QBT_TR[CONTEXT=PathBrowser]";
        button.setAttribute("aria-label", button.title);
        button.disabled = input.disabled;

        const icon = document.createElement("img");
        icon.src = "images/directory.svg";
        icon.alt = "";
        icon.width = 16;
        icon.height = 16;
        button.append(icon);

        button.addEventListener("click", (event) => {
            open({
                path: input.value.trim(),
                mode: mode,
                onSelect: (path) => {
                    input.value = path;
                    // Listeners such as the free space info react as if the path was typed.
                    // MooTools replaces the global `Event`, so the native `InputEvent` is used.
                    input.dispatchEvent(new InputEvent("input", { bubbles: true }));
                    input.focus();
                }
            });
        });

        // Some dialogs toggle `input.disabled` with a checkbox.
        const observer = new MutationObserver(() => {
            button.disabled = input.disabled;
        });
        observer.observe(input, { attributes: true, attributeFilter: ["disabled"] });

        return button;
    };

    const attachPathBrowser = () => {
        const inputs = [
            ...[...document.querySelectorAll(".pathDirectory:not(.pathBrowserInitialized)")].map(input => [input, "dirs"]),
            ...[...document.querySelectorAll(".pathFile:not(.pathBrowserInitialized)")].map(input => [input, "all"])
        ];
        for (const [input, mode] of inputs) {
            input.after(createBrowseButton(input, mode));
            input.classList.add("pathBrowserInitialized");
        }
    };

    return exports();
})();
Object.freeze(window.qBittorrent.PathBrowser);
