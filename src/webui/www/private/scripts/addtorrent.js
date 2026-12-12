/*
 * MIT License
 * Copyright (c) 2008 Ishan Arora <ishan@qbittorrent.org>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

"use strict";

window.qBittorrent ??= {};
window.qBittorrent.AddTorrent ??= (() => {
    const exports = () => {
        return {
            changeCategorySelect: changeCategorySelect,
            changeTMM: changeTMM,
            metadataCompleted: metadataCompleted,
            populateMetadata: populateMetadata,
            renameNode: renameNode,
            setWindowId: setWindowId,
            submitForm: submitForm,
            init: init
        };
    };

    let table = null;
    let torrentSizeBytes = null;
    let freeSpaceBytes = null;
    let defaultSavePath = "";
    let defaultTempPath = "";
    let defaultTempPathEnabled = false;
    let windowId = "";
    let source = "";
    let downloader = "";
    let sharedMode = false;
    let urlEntries = [];

    const clientData = window.parent.qBittorrent.ClientData;

    const getCategories = () => {
        const defaultCategory = clientData.get("add_torrent_default_category") ?? "";
        const categorySelect = document.getElementById("categorySelect");
        for (const name of window.parent.qBittorrent.Client.categoryMap.keys()) {
            const option = document.createElement("option");
            option.value = name;
            option.textContent = name;
            option.selected = name === defaultCategory;
            categorySelect.appendChild(option);
        }

        if (defaultCategory !== "")
            changeCategorySelect(categorySelect);
    };

    const getTags = () => {
        const tagsSelect = document.getElementById("tagsSelect");
        for (const tag of window.parent.qBittorrent.Client.tagMap.keys()) {
            const option = document.createElement("option");
            option.value = tag;
            option.textContent = tag;
            tagsSelect.appendChild(option);
        }

        new vanillaSelectBox("#tagsSelect", {
            maxHeight: 200,
            search: false,
            disableSelectAll: true,
            translations: {
                all: (window.parent.qBittorrent.Client.tagMap.length === 0) ? "" : "QBT_TR_JS(All)QBT_TR[CONTEXT=AddNewTorrentDialog]",
            },
            keepInlineStyles: false
        });
    };

    const getPreferences = () => {
        const pref = window.parent.qBittorrent.Cache.preferences.get();

        defaultSavePath = pref.save_path;
        defaultTempPath = pref.temp_path;
        defaultTempPathEnabled = pref.temp_path_enabled;
        document.getElementById("startTorrent").checked = !pref.add_stopped_enabled;
        document.getElementById("addToTopOfQueue").checked = pref.add_to_top_of_queue;

        const autoTMM = document.getElementById("autoTMM");
        if (pref.auto_tmm_enabled) {
            autoTMM.selectedIndex = 1;
            document.getElementById("savepath").disabled = true;
        }
        else {
            autoTMM.selectedIndex = 0;
        }
        changeTMM();

        if (pref.torrent_stop_condition === "MetadataReceived")
            document.getElementById("stopCondition").selectedIndex = 1;
        else if (pref.torrent_stop_condition === "FilesChecked")
            document.getElementById("stopCondition").selectedIndex = 2;
        else
            document.getElementById("stopCondition").selectedIndex = 0;

        if (pref.torrent_content_layout === "Subfolder")
            document.getElementById("contentLayout").selectedIndex = 1;
        else if (pref.torrent_content_layout === "NoSubfolder")
            document.getElementById("contentLayout").selectedIndex = 2;
        else
            document.getElementById("contentLayout").selectedIndex = 0;
    };

    const categorySavePath = (categoryName) => {
        const category = window.parent.qBittorrent.Client.categoryMap.get(categoryName);
        return (category === undefined) ? defaultSavePath : (category.savePath || `${defaultSavePath}/${categoryName}`);
    };

    const categoryDownloadPath = (categoryName) => {
        const category = window.parent.qBittorrent.Client.categoryMap.get(categoryName);
        if (category === undefined)
            return defaultTempPath;
        if (category.downloadPath === false)
            return "";
        return category.downloadPath || `${defaultTempPath}/${categoryName}`;
    };

    const categoryDownloadPathEnabled = (categoryName) => {
        const category = window.parent.qBittorrent.Client.categoryMap.get(categoryName);
        if ((category === undefined) || (category.downloadPath === null))
            return defaultTempPathEnabled;
        return category.downloadPath !== false;
    };

    const changeCategorySelect = (item) => {
        const categoryName = item.value;
        if (categoryName === "\\other") {
            item.nextElementSibling.hidden = false;
            item.nextElementSibling.value = "";
            item.nextElementSibling.select();

            if (isAutoTMMEnabled()) {
                document.getElementById("savepath").value = defaultSavePath;
                showFreeSpace(defaultSavePath);

                const downloadPathEnabled = categoryDownloadPathEnabled(categoryName);
                document.getElementById("useDownloadPath").checked = downloadPathEnabled;
                changeUseDownloadPath(downloadPathEnabled);
            }
        }
        else {
            item.nextElementSibling.hidden = true;
            const text = item.options[item.selectedIndex].textContent;
            item.nextElementSibling.value = text;

            if (isAutoTMMEnabled()) {
                const tempCategoryPath = categorySavePath(categoryName);
                document.getElementById("savepath").value = tempCategoryPath;
                showFreeSpace(tempCategoryPath);

                const downloadPathEnabled = categoryDownloadPathEnabled(categoryName);
                document.getElementById("useDownloadPath").checked = downloadPathEnabled;
                changeUseDownloadPath(downloadPathEnabled);
            }
        }
    };

    const changeTagsSelect = (element) => {
        const tags = Array.prototype.filter.call(element.options, (opt => opt.selected)).map(opt => opt.value);
        document.getElementById("tags").value = tags.join(",");
    };

    const isAutoTMMEnabled = () => {
        return document.getElementById("autoTMM").selectedIndex === 1;
    };

    const changeTMM = () => {
        const autoTMMEnabled = isAutoTMMEnabled();
        const savepath = document.getElementById("savepath");
        const useDownloadPath = document.getElementById("useDownloadPath");

        if (autoTMMEnabled) {
            const categorySelect = document.getElementById("categorySelect");
            const categoryName = categorySelect.options[categorySelect.selectedIndex].value;
            savepath.value = categorySavePath(categoryName);
            useDownloadPath.checked = categoryDownloadPathEnabled(categoryName);
        }
        else {
            savepath.value = defaultSavePath;
            useDownloadPath.checked = defaultTempPathEnabled;
        }

        showFreeSpace(savepath.value);
        savepath.disabled = autoTMMEnabled;
        useDownloadPath.disabled = autoTMMEnabled;

        // only submit this value when using manual tmm
        document.getElementById("useDownloadPathHidden").disabled = autoTMMEnabled;

        changeUseDownloadPath(useDownloadPath.checked);
    };

    const changeUseDownloadPath = (enabled) => {
        const downloadPath = document.getElementById("downloadPath");
        if (isAutoTMMEnabled()) {
            const categorySelect = document.getElementById("categorySelect");
            const categoryName = categorySelect.options[categorySelect.selectedIndex].value;
            downloadPath.value = enabled ? categoryDownloadPath(categoryName) : "";
            downloadPath.disabled = true;
        }
        else {
            downloadPath.value = enabled ? defaultTempPath : "";
            downloadPath.disabled = !enabled;
        }
    };

    const updateDiskInfo = () => {
        const el = document.getElementById("diskInfo");
        if (freeSpaceBytes === null)
            return;
        const free = window.qBittorrent.Misc.friendlyUnit(freeSpaceBytes, false);
        if (torrentSizeBytes === null) {
            el.textContent = "QBT_TR_JS(%1 free)QBT_TR[CONTEXT=AddNewTorrentDialog]".replace("%1", free);
            el.classList.remove("red");
        }
        else {
            const size = window.qBittorrent.Misc.friendlyUnit(torrentSizeBytes, false);
            const fits = torrentSizeBytes <= freeSpaceBytes;
            el.textContent = "QBT_TR_JS(%1 needed · %2 free)QBT_TR[CONTEXT=AddNewTorrentDialog]"
                .replace("%1", size).replace("%2", free);
            el.classList.toggle("red", !fits);
        }
    };

    const showFreeSpace = (path) => {
        if (path === "")
            return;

        const url = new URL("api/v2/app/getFreeSpaceAtPath", window.location);
        url.search = new URLSearchParams({
            path: path
        });

        fetch(url, {
                method: "GET",
                cache: "no-store"
            })
            .then(async (response) => {
                freeSpaceBytes = Number(await response.text());
                updateDiskInfo();
            })
            .catch(error => {});
    };

    let loadMetadataTimer = -1;
    const loadMetadata = (sourceUrl = undefined, downloaderName = undefined) => {
        if (sourceUrl !== undefined)
            source = sourceUrl;
        if (downloaderName !== undefined)
            downloader = downloaderName;

        fetch("api/v2/torrents/fetchMetadata", {
                method: "POST",
                body: new URLSearchParams({
                    source: source,
                    downloader: downloader
                })
            })
            .then(async (response) => {
                if (!response.ok) {
                    metadataFailed();
                    if (response.status === 415)
                        alert(await response.text());
                    return;
                }

                const data = await response.json();
                populateMetadata(data);

                if (response.status === 200)
                    metadataCompleted();
                else
                    loadMetadataTimer = loadMetadata.delay(1000);
            }, (error) => {
                console.error(error);

                loadMetadataTimer = loadMetadata.delay(1000);
            });
    };

    const metadataCompleted = (showDownloadButton = true) => {
        clearTimeout(loadMetadataTimer);
        loadMetadataTimer = -1;

        document.getElementById("metadataStatus").destroy();
        document.getElementById("loadingSpinner").style.display = "none";

        if (showDownloadButton)
            document.getElementById("saveTorrent").classList.remove("invisible");
    };

    const metadataFailed = () => {
        clearTimeout(loadMetadataTimer);
        loadMetadataTimer = -1;

        document.getElementById("metadataStatus").textContent = "Metadata retrieval failed";
        document.getElementById("metadataStatus").classList.add("red");
        document.getElementById("loadingSpinner").style.display = "none";
        document.getElementById("errorIcon").classList.remove("invisible");
    };

    const populateMetadata = (metadata) => {
        // update window title
        if (metadata.info?.name !== undefined)
            window.parent.document.getElementById(`${windowId}_title`).textContent = metadata.info.name;

        const notAvailable = "QBT_TR_JS(Not available)QBT_TR[CONTEXT=AddNewTorrentDialog]";
        const notApplicable = "QBT_TR_JS(N/A)QBT_TR[CONTEXT=AddNewTorrentDialog]";
        document.getElementById("infoHashV1").textContent = (metadata.infohash_v1 === undefined) ? notAvailable : (metadata.infohash_v1 || notApplicable);
        document.getElementById("infoHashV2").textContent = (metadata.infohash_v2 === undefined) ? notAvailable : (metadata.infohash_v2 || notApplicable);

        if (metadata.info !== undefined) {
            torrentSizeBytes = metadata.info.length ?? (metadata.info.files ?? []).reduce((sum, file) => sum + file.length, 0);
            updateDiskInfo();
        }
        if ((metadata.creation_date !== undefined) && (metadata.creation_date > 1))
            document.getElementById("createdDate").textContent = window.qBittorrent.Misc.formatDate(new Date(metadata.creation_date * 1000));
        if (metadata.comment !== undefined)
            document.getElementById("comment").textContent = metadata.comment;

        if (metadata.info?.files !== undefined) {
            const files = metadata.info.files.map((file, index) => ({
                index: index,
                name: file.path,
                size: file.length,
                priority: file.priority ?? window.qBittorrent.FileTree.FilePriority.Normal,
            }));
            window.qBittorrent.TorrentContent.updateData(files);
        }
    };

    const setWindowId = (id) => {
        windowId = id;
    };

    const openRenameDialog = (node) => {
        new window.parent.MochaUI.Window({
            id: "addTorrentRenamePage",
            icon: "images/qbittorrent-tray.svg",
            title: "QBT_TR(Renaming)QBT_TR[CONTEXT=AddNewTorrentDialog]",
            loadMethod: "iframe",
            contentURL: `addtorrent_rename.html?v=${CACHEID}&windowId=${encodeURIComponent(windowId)}&rowId=${node.rowId}&isFolder=${node.isFolder}&path=${encodeURIComponent(node.path)}`,
            scrollbars: false,
            resizable: true,
            maximizable: false,
            paddingVertical: 0,
            paddingHorizontal: 0,
            width: window.parent.qBittorrent.Dialog.limitWidthToViewport(400),
            height: 100
        });
    };

    const removeFileExtension = (path) => {
        const parentPath = window.qBittorrent.Filesystem.folderName(path);
        const filename = window.qBittorrent.Filesystem.fileName(path);
        const extensionIndex = filename.lastIndexOf(".");
        if (extensionIndex <= 0)
            return path;

        const newFileName = filename.substring(0, extensionIndex);
        return parentPath
            ? `${parentPath}${window.qBittorrent.Filesystem.PathSeparator}${newFileName}`
            : newFileName;
    };

    const getRootFolder = (filePaths) => {
        let rootFolder = "";
        for (const filePath of filePaths) {
            const pathElements = filePath.split(window.qBittorrent.Filesystem.PathSeparator).filter(item => item.length > 0);
            if (pathElements.length <= 1)
                return "";

            if (rootFolder === "")
                rootFolder = pathElements[0];
            else if (rootFolder !== pathElements[0])
                return "";
        }

        return rootFolder;
    };

    const applyContentLayout = (filePaths) => {
        const contentLayout = document.getElementById("contentLayout").value;
        if (contentLayout === "Original")
            return filePaths;

        const rootFolder = getRootFolder(filePaths);
        const originalContentLayout = (rootFolder === "") ? "NoSubfolder" : "Subfolder";
        if (contentLayout === originalContentLayout)
            return filePaths;

        if (contentLayout === "NoSubfolder")
            return filePaths.map(path => path.substring(rootFolder.length + 1));

        const subfolderName = removeFileExtension(filePaths[0]);
        return filePaths.map(path => `${subfolderName}${window.qBittorrent.Filesystem.PathSeparator}${path}`);
    };

    const renameNode = (rowId, newName) => {
        if (table === null) {
            return {
                success: false,
                errorMessage: "QBT_TR(Failed to update name)QBT_TR[CONTEXT=HttpServer]"
            };
        }

        return window.qBittorrent.TorrentContent.renameNode(rowId, newName);
    };

    const submitForm = () => {
        document.getElementById("startTorrentHidden").value = document.getElementById("startTorrent").checked ? "false" : "true";

        document.getElementById("dlLimitHidden").value = Number(document.getElementById("dlLimitText").value) * 1024;
        document.getElementById("upLimitHidden").value = Number(document.getElementById("upLimitText").value) * 1024;

        if (table !== null) {
            const files = table.getFileTreeArray()
                .filter((node) => !node.isFolder)
                .sort((node1, node2) => (node1.fileId - node2.fileId))
            ;
            document.getElementById("filePriorities").value = files
                .map((node) => node.priority)
                .join(",");

            const filePathsInput = document.getElementById("filePaths");
            filePathsInput.value = "";
            const hasRenamedPaths = files.some((node) => (node.path !== node.originalPath));
            if (hasRenamedPaths) {
                const modifiedPaths = applyContentLayout(files.map(node => node.path));
                filePathsInput.value = modifiedPaths.join("\n");
            }
        }

        if (!isAutoTMMEnabled())
            document.getElementById("useDownloadPathHidden").value = document.getElementById("useDownloadPath").checked;

        document.getElementById("loadingSpinner").style.display = "block";

        if (document.getElementById("setDefaultCategory").checked) {
            const category = document.getElementById("category").value.trim();
            clientData.set({ add_torrent_default_category: (category.length > 0) ? category : null }).catch(console.error);
        }

        const form = document.getElementById("uploadForm");
        form.querySelector("button[type=submit]").disabled = true;
        const baseFormData = new FormData(form);

        // group URLs by engine
        const groupedByEngine = new Map();
        for (const { url, engine } of urlEntries) {
            if (!groupedByEngine.has(engine))
                groupedByEngine.set(engine, []);
            groupedByEngine.get(engine).push(url);
        }

        const requests = [];
        for (const [engine, groupUrls] of groupedByEngine) {
            const groupFormData = new FormData();
            for (const [key, value] of baseFormData)
                groupFormData.append(key, value);
            groupFormData.set("urls", groupUrls.join("\n"));
            if (engine)
                groupFormData.set("downloader", engine);
            requests.push(fetch("api/v2/torrents/add", { method: "POST", body: groupFormData }));
        }

        Promise.all(requests)
            .then(async (responses) => {
                for (const response of responses) {
                    if (response.ok)
                        continue;

                    const errorMessage = await response.text();
                    alert(errorMessage || "QBT_TR(Unable to add torrent.)QBT_TR[CONTEXT=HttpServer]");
                    document.getElementById("loadingSpinner").style.display = "none";
                    form.querySelector("button[type=submit]").disabled = false;
                    return;
                }

                window.parent.qBittorrent.Client.closeFrameWindow(window);
            })
            .catch((error) => {
                alert(error.message || "QBT_TR(Unable to add torrent.)QBT_TR[CONTEXT=HttpServer]");
                document.getElementById("loadingSpinner").style.display = "none";
                form.querySelector("button[type=submit]").disabled = false;
            });
    };

    const init = (source, fetchMetadata, sharedModeParam = false, enginesParam = [], totalSizeBytes = null) => {
        sharedMode = sharedModeParam;

        // pair each URL with its (optional) engine
        urlEntries = source ? source.split("\n").map((url, i) => ({ url: url, engine: enginesParam[i] || "" })) : [];

        // shared multi-file uploads pass a precomputed total; single/per-torrent adds get size from metadata instead
        if (totalSizeBytes !== null) {
            torrentSizeBytes = Number(totalSizeBytes);
            updateDiskInfo();
        }

        if (!sharedMode) {
            const onFileRename = (selectedRows, selectedNodes) => {
                if (selectedNodes.length !== 1)
                    return;

                openRenameDialog(selectedNodes[0]);
            };

            table = window.qBittorrent.TorrentContent.init("addTorrentFilesTableDiv", window.qBittorrent.DynamicTable.AddTorrentFilesTable, undefined, onFileRename);
            if (fetchMetadata)
                loadMetadata(source, enginesParam[0]);
        }
    };

    window.addEventListener("load", async (event) => {
        // user might load this page directly (via browser magnet handler)
        // so wait for crucial initialization to complete
        await window.parent.qBittorrent.Client.initializeCaches();

        getPreferences();
        getCategories();
        getTags();
    });

    window.addEventListener("DOMContentLoaded", (event) => {
        document.getElementById("useDownloadPath").addEventListener("change", (e) => changeUseDownloadPath(e.target.checked));
        document.getElementById("tagsSelect").addEventListener("change", (e) => changeTagsSelect(e.target));
        document.getElementById("savepath").addEventListener("input", (event) => { showFreeSpace(event.target.value); });
    });

    return exports();
})();
Object.freeze(window.qBittorrent.AddTorrent);
