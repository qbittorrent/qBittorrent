/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2025 Thomas Piccirello <thomas@piccirello.com>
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

window.qBittorrent ??= {};
window.qBittorrent.TorrentContent ??= (() => {
    const exports = () => {
        return {
            init: init,
            normalizePriority: normalizePriority,
            isFolder: isFolder,
            createDownloadCheckbox: createDownloadCheckbox,
            updateDownloadCheckbox: updateDownloadCheckbox,
            createOrderInput: createOrderInput,
            updateOrderInput: updateOrderInput,
            createSequentialCheckbox: createSequentialCheckbox,
            updateSequentialCheckbox: updateSequentialCheckbox,
            updateData: updateData,
            clearFilterInputTimer: clearFilterInputTimer
        };
    };

    let torrentFilesTable;
    const FilePriority = window.qBittorrent.FileTree.FilePriority;
    const TriState = window.qBittorrent.FileTree.TriState;
    let torrentFilesFilterInputTimer = -1;
    let onFilePriorityChanged = null;
    let onFileOrderChanged = null;
    let onFileSequentialChanged = null;

    const MaxFileOrder = 2147483647;
    const FileOrderPositionCount = 10;

    /**
     * Maps a priority value to "do not download" (Ignored), "download" (Normal) or Mixed (folders only).
     * The server may still report legacy priority values (e.g. 6 or 7) for wanted files, these mean "download".
     */
    const normalizePriority = (priority) => {
        priority = Number(priority);

        switch (priority) {
            case FilePriority.Ignored:
            case FilePriority.Mixed:
                return priority;
            default:
                return FilePriority.Normal;
        }
    };

    const triStateFromPriority = (priority) => {
        switch (normalizePriority(priority)) {
            case FilePriority.Ignored:
                return TriState.Unchecked;
            case FilePriority.Normal:
                return TriState.Checked;
            case FilePriority.Mixed:
                return TriState.Partial;
        }
    };

    const priorityFromTriState = (state) => {
        switch (state) {
            case TriState.Unchecked:
                return FilePriority.Ignored;
            case TriState.Checked:
                return FilePriority.Normal;
            case TriState.Partial:
                return FilePriority.Mixed;
        }
    };

    const isFolder = (fileId) => {
        return fileId === -1;
    };

    const getAllChildren = (id, fileId) => {
        const node = torrentFilesTable.getNode(id);
        const rowIds = [node.rowId];
        const fileIds = [node.fileId];

        const getChildFiles = (node) => {
            rowIds.push(node.rowId);
            fileIds.push(node.fileId);

            if (node.isFolder) {
                for (const child of node.children)
                    getChildFiles(child);
            }
        };

        for (const child of node.children)
            getChildFiles(child);

        return {
            rowIds: rowIds,
            fileIds: fileIds
        };
    };

    const fileCheckboxClicked = (e) => {
        e.stopPropagation();

        const checkbox = e.target;
        const priority = checkbox.checked ? FilePriority.Normal : FilePriority.Ignored;
        const id = checkbox.getAttribute("data-id");
        const fileId = Number(checkbox.getAttribute("data-file-id"));

        const rows = getAllChildren(id, fileId);

        setFilePriority(rows.rowIds, rows.fileIds, priority);
        updateParentFolder(id);
    };

    const createDownloadCheckbox = (id, fileId, checked) => {
        const checkbox = document.createElement("input");
        checkbox.type = "checkbox";
        checkbox.setAttribute("data-id", id);
        checkbox.setAttribute("data-file-id", fileId);
        checkbox.addEventListener("click", (event) => fileCheckboxClicked(event));

        updateCheckbox(checkbox, checked);
        return checkbox;
    };

    const updateDownloadCheckbox = (checkbox, id, fileId, checked) => {
        checkbox.setAttribute("data-id", id);
        checkbox.setAttribute("data-file-id", fileId);
        updateCheckbox(checkbox, checked);
    };

    const updateCheckbox = (checkbox, checked) => {
        switch (checked) {
            case TriState.Checked:
                setCheckboxChecked(checkbox);
                break;
            case TriState.Unchecked:
                setCheckboxUnchecked(checkbox);
                break;
            case TriState.Partial:
                setCheckboxPartial(checkbox);
                break;
        }
    };

    const fileOrderInputChanged = (e) => {
        const input = e.target;
        const node = torrentFilesTable.getNode(input.getAttribute("data-id"));
        if ((node === null) || node.isFolder)
            return;

        const text = input.value.trim();
        const order = (text === "") ? 0 : Number(text);
        if (input.validity.badInput || !Number.isInteger(order) || (order < 0)) {
            input.value = (node.order > 0) ? node.order.toString() : "";
            return;
        }

        const newOrder = Math.min(order, MaxFileOrder);
        input.value = (newOrder > 0) ? newOrder.toString() : "";
        setFileOrder(new Map([[node.fileId, newOrder]]));
    };

    const fileOrderInputKeyDown = (e) => {
        // prevent the table from handling the keys (e.g. collapsing folders) while editing
        e.stopPropagation();

        if (e.key === "Escape") {
            const input = e.target;
            const node = torrentFilesTable.getNode(input.getAttribute("data-id"));
            if (node !== null)
                input.value = (node.order > 0) ? node.order.toString() : "";
            input.blur();
        }
    };

    const createOrderInput = (id, fileId, order, isFolder) => {
        const input = document.createElement("input");
        input.type = "number";
        input.min = "0";
        input.max = MaxFileOrder.toString();
        input.step = "1";
        input.classList.add("fileOrderInput");
        input.addEventListener("change", (event) => fileOrderInputChanged(event));
        input.addEventListener("keydown", (event) => fileOrderInputKeyDown(event));

        updateOrderInput(input, id, fileId, order, isFolder);
        return input;
    };

    const updateOrderInput = (input, id, fileId, order, isFolder) => {
        // don't overwrite the value while the user is editing it
        const isEditing = (document.activeElement === input) && (input.getAttribute("data-id") === id.toString());

        input.setAttribute("data-id", id);
        input.setAttribute("data-file-id", fileId);
        input.classList.toggle("invisible", isFolder);
        if (!isEditing)
            input.value = (order > 0) ? order.toString() : "";
    };

    const fileSequentialCheckboxClicked = (e) => {
        e.stopPropagation();

        const checkbox = e.target;
        const node = torrentFilesTable.getNode(checkbox.getAttribute("data-id"));
        if ((node === null) || node.isFolder)
            return;

        setFileSequential([node], checkbox.checked);
    };

    const createSequentialCheckbox = (id, fileId, sequential, isFolder) => {
        const checkbox = document.createElement("input");
        checkbox.type = "checkbox";
        checkbox.addEventListener("click", (event) => fileSequentialCheckboxClicked(event));

        updateSequentialCheckbox(checkbox, id, fileId, sequential, isFolder);
        return checkbox;
    };

    const updateSequentialCheckbox = (checkbox, id, fileId, sequential, isFolder) => {
        checkbox.setAttribute("data-id", id);
        checkbox.setAttribute("data-file-id", fileId);
        checkbox.classList.toggle("invisible", isFolder);
        checkbox.checked = sequential;
    };

    const switchGlobalCheckboxState = (e) => {
        e.stopPropagation();

        const checkbox = e.target;
        const checked = (checkbox.state === TriState.Checked) ? TriState.Unchecked : TriState.Checked;
        if (checked === TriState.Unchecked)
            setCheckboxUnchecked(checkbox);
        else
            setCheckboxChecked(checkbox);

        const fileIds = [];
        const priority = (checkbox.state === TriState.Checked) ? FilePriority.Normal : FilePriority.Ignored;
        for (const row of torrentFilesTable.rows.values()) {
            const node = torrentFilesTable.getNode(row.rowId);
            if (onFilePriorityChanged && (node.priority !== priority))
                fileIds.push(node.fileId);
            node.priority = priority;
            node.checked = checked;
        }
        torrentFilesTable.updateTable(true);

        if (onFilePriorityChanged)
            onFilePriorityChanged(fileIds, priority);
    };

    const setCheckboxChecked = (checkbox) => {
        checkbox.state = TriState.Checked;
        checkbox.indeterminate = false;
        checkbox.checked = true;
    };

    const setCheckboxUnchecked = (checkbox) => {
        checkbox.state = TriState.Unchecked;
        checkbox.indeterminate = false;
        checkbox.checked = false;
    };

    const setCheckboxPartial = (checkbox) => {
        checkbox.state = TriState.Partial;
        checkbox.indeterminate = true;
    };

    const setFilePriority = (ids, fileIds, priority) => {
        priority = normalizePriority(priority);

        if (onFilePriorityChanged)
            onFilePriorityChanged(fileIds, priority);

        const nodes = ids.map((id) => {
            const node = torrentFilesTable.getNode(id.toString());
            node.priority = priority;
            node.checked = triStateFromPriority(priority);
            return node;
        });

        // must update all nodes above before recalculating
        for (const node of nodes)
            node.calculateRemaining();
    };

    const getFileNodes = () => {
        return torrentFilesTable.getFileTreeArray().filter((node) => !node.isFolder);
    };

    /**
     * Returns the selected files in the order they are shown. A selected folder means all of its files.
     */
    const getSelectedFileNodes = () => {
        const selectedRowIds = new Set(torrentFilesTable.selectedRowsIds().map(Number));
        if (selectedRowIds.size === 0)
            return [];

        const isSelected = (node) => {
            for (let current = node; ((current !== null) && (current.rowId !== null)); current = current.root) {
                if (selectedRowIds.has(current.rowId))
                    return true;
            }
            return false;
        };

        return getFileNodes().filter(isSelected);
    };

    /**
     * Applies new download order values to files.
     * @param {Map<number, number>} newOrders - maps file ids to their new download order
     */
    const setFileOrder = (newOrders) => {
        // group the changed files by their new order, since the API accepts one order value per request
        const changes = new Map();
        for (const node of getFileNodes()) {
            const order = newOrders.get(node.fileId);
            if ((order === undefined) || (order === node.order))
                continue;

            node.order = order;
            const fileIds = changes.get(order);
            if (fileIds === undefined)
                changes.set(order, [node.fileId]);
            else
                fileIds.push(node.fileId);
        }

        if (changes.size === 0)
            return;

        torrentFilesTable.updateTable(true);

        if (onFileOrderChanged)
            onFileOrderChanged(changes);
    };

    const setFileSequential = (nodes, sequential) => {
        const changedNodes = nodes.filter((node) => !node.isFolder && (node.sequential !== sequential));
        if (changedNodes.length === 0)
            return;

        for (const node of changedNodes)
            node.sequential = sequential;
        torrentFilesTable.updateTable(true);

        if (onFileSequentialChanged)
            onFileSequentialChanged(changedNodes.map((node) => node.fileId), sequential);
    };

    /**
     * Returns the ranked files ordered by their download order. Ties are kept in file id order.
     */
    const rankedFilesInOrder = (nodes) => {
        return nodes
            .filter((node) => node.order > 0)
            .sort((node1, node2) => ((node1.order !== node2.order) ? (node1.order - node2.order) : (node1.fileId - node2.fileId)));
    };

    /**
     * Returns new download order values where `orderedNodes` are ranked 1..n and all other files are unranked.
     */
    const makeCompactOrder = (nodes, orderedNodes) => {
        const newOrders = new Map(nodes.map((node) => [node.fileId, 0]));
        let rank = 0;
        for (const node of orderedNodes)
            newOrders.set(node.fileId, Math.min(++rank, MaxFileOrder));
        return newOrders;
    };

    const downloadSelectedFirst = () => {
        const selectedNodes = getSelectedFileNodes();
        if (selectedNodes.length === 0)
            return;

        // Selected files go to the top (keeping their current rank order, unranked ones in shown order),
        // followed by the other ranked files in their current order.
        const fileNodes = getFileNodes();
        const selectedSet = new Set(selectedNodes);
        const selectedRanked = rankedFilesInOrder(selectedNodes);
        const selectedUnranked = selectedNodes.filter((node) => node.order <= 0);
        const otherRanked = rankedFilesInOrder(fileNodes).filter((node) => !selectedSet.has(node));

        setFileOrder(makeCompactOrder(fileNodes, [...selectedRanked, ...selectedUnranked, ...otherRanked]));
    };

    const downloadSelectedLast = () => {
        const selectedNodes = getSelectedFileNodes();
        if (selectedNodes.length === 0)
            return;

        // Other ranked files keep their order, selected files are appended after them in shown order.
        const fileNodes = getFileNodes();
        const selectedSet = new Set(selectedNodes);
        const otherRanked = rankedFilesInOrder(fileNodes).filter((node) => !selectedSet.has(node));

        setFileOrder(makeCompactOrder(fileNodes, [...otherRanked, ...selectedNodes]));
    };

    const rankSelectedByShownOrder = () => {
        const selectedNodes = getSelectedFileNodes();
        if (selectedNodes.length === 0)
            return;

        // Selected files get consecutive ranks in the order they are shown, after all other ranked files.
        const selectedSet = new Set(selectedNodes);
        let maxRank = 0;
        for (const node of getFileNodes()) {
            if (!selectedSet.has(node))
                maxRank = Math.max(maxRank, node.order);
        }

        const newOrders = new Map();
        for (const node of selectedNodes)
            newOrders.set(node.fileId, ((maxRank < MaxFileOrder) ? ++maxRank : maxRank));

        setFileOrder(newOrders);
    };

    const clearSelectedOrder = () => {
        setFileOrder(new Map(getSelectedFileNodes().map((node) => [node.fileId, 0])));
    };

    const setSelectedOrder = (order) => {
        setFileOrder(new Map(getSelectedFileNodes().map((node) => [node.fileId, order])));
    };

    // Context menu actions of the "Position 1" to "Position N" items.
    // Note: MooTools replaces `Array.from()`, so a plain loop is used.
    const fileOrderPositionActions = () => {
        const actions = {};
        for (let position = 1; position <= FileOrderPositionCount; ++position) {
            actions[`FileOrderPosition${position}`] = (element, ref) => {
                setSelectedOrder(position);
            };
        }
        return actions;
    };

    const setSelectedOrderCustom = () => {
        const selectedNodes = getSelectedFileNodes();
        if (selectedNodes.length === 0)
            return;

        // prefill with the order shared by all selected files, if any
        const commonOrder = selectedNodes[0].order;
        const isCommon = (commonOrder > 0) && selectedNodes.every((node) => (node.order === commonOrder));
        const defaultValue = isCommon ? commonOrder : 1;

        const text = window.prompt("QBT_TR(Download order position (1 = first):)QBT_TR[CONTEXT=TorrentContent]", defaultValue.toString());
        if (text === null)
            return;

        const trimmed = text.trim();
        const order = Number(trimmed);
        if (!/^\d+$/.test(trimmed) || !Number.isSafeInteger(order) || (order < 1) || (order > MaxFileOrder)) {
            alert("QBT_TR(Please enter a whole number between 1 and %1.)QBT_TR[CONTEXT=TorrentContent]".replace("%1", MaxFileOrder));
            return;
        }

        setSelectedOrder(order);
    };

    const updateData = (files) => {
        const rows = files.map((file, index) => {
            const ignore = (normalizePriority(file.priority) === FilePriority.Ignored);
            const row = {
                fileId: index,
                checked: (ignore ? TriState.Unchecked : TriState.Checked),
                fileName: file.name,
                name: window.qBittorrent.Filesystem.fileName(file.name),
                size: file.size,
                progress: window.qBittorrent.Misc.toFixedPointString((file.progress * 100), 1),
                priority: normalizePriority(file.priority),
                availability: file.availability,
                order: file.order ?? 0,
                sequential: file.sequential ?? false
            };

            return row;
        });

        addRowsToTable(rows);
        torrentFilesTable.updateHeaderCheckbox();
    };

    const addRowsToTable = (rows) => {
        const selectedFiles = torrentFilesTable.selectedRowsIds();
        let rowId = 0;

        const rootNode = new window.qBittorrent.FileTree.FolderNode();

        for (const row of rows) {
            const pathItems = row.fileName.split(window.qBittorrent.Filesystem.PathSeparator);

            pathItems.pop(); // remove last item (i.e. file name)
            let parent = rootNode;
            for (const folderName of pathItems) {
                if (folderName === ".unwanted")
                    continue;

                let folderNode = null;
                if (parent.children !== null) {
                    for (let i = 0; i < parent.children.length; ++i) {
                        const childFolder = parent.children[i];
                        if (childFolder.name === folderName) {
                            folderNode = childFolder;
                            break;
                        }
                    }
                }

                if (folderNode === null) {
                    folderNode = new window.qBittorrent.FileTree.FolderNode();
                    folderNode.path = (parent.path === "")
                        ? folderName
                        : [parent.path, folderName].join(window.qBittorrent.Filesystem.PathSeparator);
                    folderNode.name = folderName;
                    folderNode.rowId = rowId;
                    folderNode.root = parent;
                    parent.addChild(folderNode);

                    ++rowId;
                }

                parent = folderNode;
            }

            const isChecked = row.checked ? TriState.Checked : TriState.Unchecked;
            const childNode = new window.qBittorrent.FileTree.FileNode();
            childNode.name = row.name;
            childNode.path = row.fileName;
            childNode.rowId = rowId;
            childNode.fileId = row.fileId;
            childNode.size = row.size;
            childNode.checked = isChecked;
            childNode.progress = row.progress;
            childNode.priority = row.priority;
            childNode.availability = row.availability;
            childNode.order = row.order;
            childNode.sequential = row.sequential;
            childNode.root = parent;
            parent.addChild(childNode);

            ++rowId;
        }

        torrentFilesTable.populateTable(rootNode);
        torrentFilesTable.updateTable();

        if (selectedFiles.length > 0)
            torrentFilesTable.reselectRows(selectedFiles);
    };

    const filesPriorityMenuClicked = (priority) => {
        const selectedRows = torrentFilesTable.selectedRowsIds();
        if (selectedRows.length === 0)
            return;

        const rowIds = [];
        const fileIds = [];
        for (const rowId of selectedRows) {
            rowIds.push(rowId);
            fileIds.push(Number(torrentFilesTable.getRowFileId(rowId)));
        }

        const uniqueRowIds = new Set();
        const uniqueFileIds = new Set();
        for (const [i, rowId] of rowIds.entries()) {
            const rows = getAllChildren(rowId, fileIds[i]);
            for (const rowId of rows.rowIds)
                uniqueRowIds.add(rowId);
            for (const fileId of rows.fileIds)
                uniqueFileIds.add(fileId);
        }

        setFilePriority([...uniqueRowIds.keys()], [...uniqueFileIds.keys()], priority);
        for (const id of rowIds)
            updateParentFolder(id);
    };

    const updateParentFolder = (id) => {
        const updateComplete = () => {
            // we've finished recursing
            torrentFilesTable.updateHeaderCheckbox();
            torrentFilesTable.calculateRemaining();
            torrentFilesTable.updateTable(true);
        };

        const node = torrentFilesTable.getNode(id);
        const parent = node.parent;
        if (parent === torrentFilesTable.getRoot()) {
            updateComplete();
            return;
        }

        const siblings = parent.children;

        let checkedCount = 0;
        let uncheckedCount = 0;
        let indeterminateCount = 0;
        for (const sibling of siblings) {
            switch (sibling.checked) {
                case TriState.Checked:
                    ++checkedCount;
                    break;
                case TriState.Unchecked:
                    ++uncheckedCount;
                    break;
                case TriState.Partial:
                    ++indeterminateCount;
                    break;
            }
        }

        const currentCheckboxState = parent.checked;
        let desiredCheckboxState = TriState.Unchecked;
        if ((indeterminateCount > 0) || ((checkedCount > 0) && (uncheckedCount > 0)))
            desiredCheckboxState = TriState.Partial;
        else if (checkedCount > 0)
            desiredCheckboxState = TriState.Checked;

        if (currentCheckboxState !== desiredCheckboxState) {
            const node = torrentFilesTable.getNode(parent.rowId.toString());
            node.priority = priorityFromTriState(desiredCheckboxState);
            node.checked = desiredCheckboxState;

            updateParentFolder(parent.rowId);
        }
        else {
            updateComplete();
        }
    };

    const init = (tableId, tableClass, onFilePriorityChangedHandler = undefined, onFileRenameHandler = undefined, onFileOrderChangedHandler = undefined, onFileSequentialChangedHandler = undefined) => {
        if (onFilePriorityChangedHandler !== undefined)
            onFilePriorityChanged = onFilePriorityChangedHandler;
        if (onFileOrderChangedHandler !== undefined)
            onFileOrderChanged = onFileOrderChangedHandler;
        if (onFileSequentialChangedHandler !== undefined)
            onFileSequentialChanged = onFileSequentialChangedHandler;

        torrentFilesTable = new tableClass();

        // fill in the position numbers of the "Position %1" menu items
        for (let position = 1; position <= FileOrderPositionCount; ++position) {
            const anchor = document.querySelector(`#torrentFilesMenu a[href="#FileOrderPosition${position}"]`);
            if (anchor === null)
                continue;
            for (const node of anchor.childNodes) {
                if (node.nodeType === Node.TEXT_NODE)
                    node.textContent = node.textContent.replace("%1", position);
            }
        }

        const torrentFilesContextMenu = new window.qBittorrent.ContextMenu.ContextMenu({
            targets: `#${tableId} tbody tr`,
            menu: "torrentFilesMenu",
            actions: {
                Rename: (element, ref) => {
                    if (onFileRenameHandler !== undefined) {
                        const nodes = torrentFilesTable.selectedRowsIds().map(row => torrentFilesTable.getNode(row));
                        onFileRenameHandler(torrentFilesTable.selectedRows, nodes);
                    }
                },
                Download: async (element, ref) => {
                    for (const url of getSelectedFilesURL()) {
                        await window.qBittorrent.Misc.downloadFileStream(url);

                        // https://stackoverflow.com/questions/53560991/automatic-file-downloads-limited-to-10-files-on-chrome-browser
                        await window.qBittorrent.Misc.sleep(1000);
                    }
                },
                CopyPath: async (element, ref) => {
                    const torrentID = torrentsTable.getCurrentTorrentID();
                    const torrentRow = torrentsTable.getRow(torrentID);
                    const savePath = torrentsTable.getRowData(torrentRow, true).save_path;

                    const files = [];
                    for (const rowID of torrentFilesTable.selectedRowsIds()) {
                        const names = [];
                        for (let node = torrentFilesTable.getNode(rowID);; node = node.parent) {
                            names.push(node.name);
                            if (node.depth <= 0)
                                break;
                        }
                        names.push(savePath);
                        names.reverse();

                        files.push(names.join(window.qBittorrent.Filesystem.getServerPathSeparator()));
                    }

                    await clipboardCopy(files.join("\n"));
                },
                CopyDownloadURL: async (element, ref) => {
                    const url = getSelectedFilesURL().join("\n");
                    await clipboardCopy(url);
                },
                FilePrioIgnore: (element, ref) => {
                    filesPriorityMenuClicked(FilePriority.Ignored);
                },
                FileOrderFirst: (element, ref) => {
                    downloadSelectedFirst();
                },
                FileOrderLast: (element, ref) => {
                    downloadSelectedLast();
                },
                FileOrderShown: (element, ref) => {
                    rankSelectedByShownOrder();
                },
                FileOrderRemove: (element, ref) => {
                    clearSelectedOrder();
                },
                FileOrderCustom: (element, ref) => {
                    setSelectedOrderCustom();
                },
                ...fileOrderPositionActions(),
                FileSequential: (element, ref) => {
                    setFileSequential(getSelectedFileNodes(), !ref.getItemChecked("FileSequential"));
                }
            },
            offsets: {
                x: 0,
                y: 2
            },
            onShow: function() {
                let hasFolder = false;
                let isAllComplete = true;
                for (const rowID of torrentFilesTable.selectedRowsIds()) {
                    const node = torrentFilesTable.getNode(rowID);
                    const isFullyDownloaded = node.progress >= 100;

                    if (node.isFolder)
                        hasFolder = true;
                    if (!isFullyDownloaded)
                        isAllComplete = false;
                }

                const selectedFileNodes = getSelectedFileNodes();
                this.setItemChecked("FileSequential", ((selectedFileNodes.length > 0) && selectedFileNodes.every((node) => node.sequential)));

                // add torrent file list doesn't have "CopyDownloadURL", "Download" actions yet
                if (torrentFilesTable.constructor.name === "AddTorrentFilesTable")
                    return;

                const fileOnlyActions = ["CopyDownloadURL", "Download"];
                if (hasFolder) {
                    for (const action of fileOnlyActions) {
                        this.setEnabled(action, false)
                            .setTooltip(action, "QBT_TR(Not available for folders)QBT_TR[CONTEXT=TorrentContent]");
                    }
                }
                else {
                    // only files are selected
                    for (const action of fileOnlyActions) {
                        this.setEnabled(action, isAllComplete)
                            .setTooltip(action, (isAllComplete ? "" : "QBT_TR(Unavailable until all selected files are downloaded)QBT_TR[CONTEXT=TorrentContent]"));
                    }
                }
            }
        });

        torrentFilesTable.setup(tableId, "torrentFilesTableFixedHeaderDiv", torrentFilesContextMenu);
        torrentFilesTable.headerCheckboxClickHandler = switchGlobalCheckboxState;
        torrentFilesTable.injectHeaderCheckbox();

        // default sort by name column
        if (torrentFilesTable.getSortedColumn() === null)
            torrentFilesTable.setSortedColumn("name");

        // listen for changes to torrentFilesFilterInput
        document.getElementById("torrentFilesFilterInput").addEventListener("input", (event) => {
            clearTimeout(torrentFilesFilterInputTimer);
            torrentFilesFilterInputTimer = -1;

            const value = document.getElementById("torrentFilesFilterInput").value;
            torrentFilesTable.setFilter(value);

            torrentFilesFilterInputTimer = setTimeout(() => {
                torrentFilesFilterInputTimer = -1;

                torrentFilesTable.updateTable();

                if (value.trim() === "")
                    torrentFilesTable.collapseAllNodes();
                else
                    torrentFilesTable.expandAllNodes();
            }, window.qBittorrent.Misc.FILTER_INPUT_DELAY);
        });

        return torrentFilesTable;
    };

    const clearFilterInputTimer = () => {
        clearTimeout(torrentFilesFilterInputTimer);
        torrentFilesFilterInputTimer = -1;
    };

    const getSelectedFilesURL = () => {
        const torrentID = torrentsTable.getCurrentTorrentID();
        if (torrentID.length === 0)
            return [];

        const urls = [];
        for (const rowId of torrentFilesTable.selectedRowsIds()) {
            const node = torrentFilesTable.getNode(rowId);
            const url = new URL("api/v2/torrents/downloadFile", window.location);
            url.search = new URLSearchParams({
                hash: torrentID,
                file: node.fileId
            });
            urls.push(url.toString());
        }
        return urls;
    };

    return exports();
})();
Object.freeze(window.qBittorrent.TorrentContent);
