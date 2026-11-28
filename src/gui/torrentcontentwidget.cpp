/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2022-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2014  Ivan Sorokin <vanyacpp@gmail.com>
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

#include "torrentcontentwidget.h"

#include <algorithm>
#include <functional>
#include <limits>

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QModelIndexList>
#include <QOverload>
#include <QSet>
#include <QShortcut>
#include <QWheelEvent>

#include "base/bittorrent/torrentcontenthandler.h"
#include "base/global.h"
#include "base/path.h"
#include "base/utils/string.h"
#include "autoexpandabledialog.h"
#include "raisedmessagebox.h"
#include "torrentcontentfiltermodel.h"
#include "torrentcontentitemdelegate.h"
#include "torrentcontentlayoutdialog.h"
#include "torrentcontentmodel.h"
#include "torrentcontentmodelitem.h"
#include "uithememanager.h"
#include "utils.h"

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

namespace
{
    QList<QPersistentModelIndex> toPersistentIndexes(const QModelIndexList &indexes)
    {
        QList<QPersistentModelIndex> persistentIndexes;
        persistentIndexes.reserve(indexes.size());
        for (const QModelIndex &index : indexes)
            persistentIndexes.emplaceBack(index);

        return persistentIndexes;
    }

    // Returns ranked file indexes (rank > 0) ordered by rank, keeping the current relative order.
    // Ties are kept in file index order.
    QList<int> rankedFilesInOrder(const QList<int> &fileOrder)
    {
        QList<int> ranked;
        for (int i = 0; i < fileOrder.size(); ++i)
        {
            if (fileOrder[i] > 0)
                ranked.append(i);
        }

        std::ranges::stable_sort(ranked, [&fileOrder](const int left, const int right)
        {
            return fileOrder[left] < fileOrder[right];
        });
        return ranked;
    }

    // Assigns consecutive ranks starting from 1 to the given files, all other files become unranked.
    QList<int> makeCompactOrder(const int filesCount, const QList<int> &orderedFiles)
    {
        QList<int> order(filesCount, 0);
        int rank = 0;
        for (const int fileIndex : orderedFiles)
            order[fileIndex] = ++rank;
        return order;
    }
}

TorrentContentWidget::TorrentContentWidget(QWidget *parent)
    : QTreeView(parent)
{
    setDragDropMode(QAbstractItemView::DragOnly);
    setDragEnabled(false);
    setSelectionMode(QAbstractItemView::MultiSelection);
    setExpandsOnDoubleClick(false);
    setSortingEnabled(true);
    setUniformRowHeights(true);
    header()->setSortIndicator(0, Qt::AscendingOrder);
    header()->setFirstSectionMovable(true);
    header()->setContextMenuPolicy(Qt::CustomContextMenu);

    m_model = new TorrentContentModel(this);
    connect(m_model, &TorrentContentModel::renameFailed, this, [this](const QString &errorMessage)
    {
        RaisedMessageBox::warning(this, tr("Rename error"), errorMessage, QMessageBox::Ok);
    });

    m_filterModel = new TorrentContentFilterModel(this);
    m_filterModel->setSourceModel(m_model);
    QTreeView::setModel(m_filterModel);

    auto *itemDelegate = new TorrentContentItemDelegate(this);
    setItemDelegate(itemDelegate);

    connect(this, &QAbstractItemView::clicked, this, qOverload<const QModelIndex &>(&QAbstractItemView::edit));
    connect(this, &QAbstractItemView::doubleClicked, this, &TorrentContentWidget::onItemDoubleClicked);
    connect(this, &QWidget::customContextMenuRequested, this, &TorrentContentWidget::displayContextMenu);
    connect(header(), &QWidget::customContextMenuRequested, this, &TorrentContentWidget::displayColumnHeaderMenu);
    connect(header(), &QHeaderView::sectionMoved, this, &TorrentContentWidget::stateChanged);
    connect(header(), &QHeaderView::sectionResized, this, &TorrentContentWidget::stateChanged);
    connect(header(), &QHeaderView::sortIndicatorChanged, this, &TorrentContentWidget::stateChanged);

    const auto *renameFileHotkey = new QShortcut(Qt::Key_F2, this, nullptr, nullptr, Qt::WidgetShortcut);
    connect(renameFileHotkey, &QShortcut::activated, this, &TorrentContentWidget::renameSelectedFile);

    connect(model(), &QAbstractItemModel::modelReset, this, &TorrentContentWidget::expandRecursively);
}

void TorrentContentWidget::setContentHandler(BitTorrent::TorrentContentHandler *contentHandler)
{
    m_model->setContentHandler(contentHandler);
    if (!contentHandler)
        return;
}

BitTorrent::TorrentContentHandler *TorrentContentWidget::contentHandler() const
{
    return m_model->contentHandler();
}

void TorrentContentWidget::refresh()
{
    setUpdatesEnabled(false);
    m_model->refresh();
    setUpdatesEnabled(true);
}

bool TorrentContentWidget::openByEnterKey() const
{
    return m_openFileHotkeyEnter;
}

void TorrentContentWidget::setOpenByEnterKey(const bool value)
{
    if (value == openByEnterKey())
        return;

    if (value)
    {
        m_openFileHotkeyReturn = new QShortcut(Qt::Key_Return, this, nullptr, nullptr, Qt::WidgetShortcut);
        connect(m_openFileHotkeyReturn, &QShortcut::activated, this, &TorrentContentWidget::openSelectedFile);
        m_openFileHotkeyEnter = new QShortcut(Qt::Key_Enter, this, nullptr, nullptr, Qt::WidgetShortcut);
        connect(m_openFileHotkeyEnter, &QShortcut::activated, this, &TorrentContentWidget::openSelectedFile);
    }
    else
    {
        delete m_openFileHotkeyEnter;
        m_openFileHotkeyEnter = nullptr;
        delete m_openFileHotkeyReturn;
        m_openFileHotkeyReturn = nullptr;
    }
}

TorrentContentWidget::DoubleClickAction TorrentContentWidget::doubleClickAction() const
{
    return m_doubleClickAction;
}

void TorrentContentWidget::setDoubleClickAction(DoubleClickAction action)
{
    m_doubleClickAction = action;
}

TorrentContentWidget::ColumnsVisibilityMode TorrentContentWidget::columnsVisibilityMode() const
{
    return m_columnsVisibilityMode;
}

void TorrentContentWidget::setColumnsVisibilityMode(ColumnsVisibilityMode mode)
{
    m_columnsVisibilityMode = mode;
}

int TorrentContentWidget::getFileIndex(const QModelIndex &index) const
{
    return m_filterModel->getFileIndex(index);
}

Path TorrentContentWidget::getItemPath(const QModelIndex &index) const
{
    Path path;
    for (QModelIndex i = index; i.isValid(); i = i.parent())
        path = Path(i.data().toString()) / path;
    return path;
}

void TorrentContentWidget::setFilterPattern(const QString &patternText, const FilterPatternFormat format)
{
    if (format == FilterPatternFormat::PlainText)
    {
        m_filterModel->setFilterFixedString(patternText);
        m_filterModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
    }
    else
    {
        const QString pattern = ((format == FilterPatternFormat::Regex)
                ? patternText : Utils::String::wildcardToRegexPattern(patternText));
        m_filterModel->setFilterRegularExpression(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption));
    }

    if (patternText.isEmpty())
    {
        collapseAll();
        expand(m_filterModel->index(0, 0));
    }
    else
    {
        expandAll();
    }
}

void TorrentContentWidget::checkAll()
{
    for (int i = 0; i < model()->rowCount(); ++i)
        model()->setData(model()->index(i, TorrentContentModelItem::COL_NAME), Qt::Checked, Qt::CheckStateRole);
}

void TorrentContentWidget::checkNone()
{
    for (int i = 0; i < model()->rowCount(); ++i)
        model()->setData(model()->index(i, TorrentContentModelItem::COL_NAME), Qt::Unchecked, Qt::CheckStateRole);
}

void TorrentContentWidget::setContentDragAllowed(const bool allowed)
{
    m_contentDragAllowed = allowed;
}

void TorrentContentWidget::setContentDragEnabled(const bool enabled)
{
    m_contentDragEnabled = enabled;
}

void TorrentContentWidget::mousePressEvent(QMouseEvent *event)
{
    if (m_contentDragAllowed)
    {
        const bool hasAlt = event->modifiers().testFlag(Qt::AltModifier);
        setDragEnabled(hasAlt ? !m_contentDragEnabled : m_contentDragEnabled);
    }

    QTreeView::mousePressEvent(event);
}

void TorrentContentWidget::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() != Qt::Key_Space) && (event->key() != Qt::Key_Select))
    {
        QTreeView::keyPressEvent(event);
        return;
    }

    event->accept();

    const QVariant value = currentNameCell().data(Qt::CheckStateRole);
    if (!value.isValid())
    {
        Q_ASSERT(false);
        return;
    }

    const Qt::CheckState state = (static_cast<Qt::CheckState>(value.toInt()) == Qt::Checked)
                                 ? Qt::Unchecked : Qt::Checked;
    const QList<QPersistentModelIndex> selection = toPersistentIndexes(selectionModel()->selectedRows(TorrentContentModelItem::COL_NAME));

    for (const QPersistentModelIndex &index : selection)
        model()->setData(index, state, Qt::CheckStateRole);
}

void TorrentContentWidget::renameSelectedFile()
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows(0);
    if (selectedIndexes.size() != 1)
        return;

    const QPersistentModelIndex modelIndex = selectedIndexes.first();
    if (!modelIndex.isValid())
        return;

    // Ask for new name
    const bool isFile = (m_filterModel->itemType(modelIndex) == TorrentContentModelItem::FileType);
    bool ok = false;
    QString newName = AutoExpandableDialog::getText(this, tr("Renaming"), tr("New name:"), QLineEdit::Normal
            , modelIndex.data().toString(), &ok, isFile).trimmed();
    if (!ok || !modelIndex.isValid())
        return;

    model()->setData(modelIndex, newName);
}

void TorrentContentWidget::batchRenameFiles()
{
    const QModelIndexList selectedRows = selectionModel()->selectedRows();
    QSet<int> fileIndexes;
    for (const QModelIndex &rowIndex : selectedRows)
        fileIndexes.unite(m_filterModel->getFileIndexes(rowIndex));

    auto *dialog = new TorrentContentLayoutDialog(m_model->contentHandler(), fileIndexes, this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(m_model->contentHandler(), &QObject::destroyed, dialog, &QDialog::reject);
    dialog->open();
}

void TorrentContentWidget::setSelectedWanted(const bool wanted)
{
    const QList<QPersistentModelIndex> selectedRows = toPersistentIndexes(selectionModel()->selectedRows(Name));
    for (const QPersistentModelIndex &index : selectedRows)
        model()->setData(index, (wanted ? Qt::Checked : Qt::Unchecked), Qt::CheckStateRole);
}

QList<int> TorrentContentWidget::selectedFileIndexesInDisplayOrder() const
{
    // Walk the (sorted and filtered) tree in the order the user sees it.
    // A selected folder contributes all of its files.
    QList<int> result;
    QSet<int> seen;

    const std::function<void (const QModelIndex &, bool)> visit = [&](const QModelIndex &parent, const bool parentSelected)
    {
        const int rows = m_filterModel->rowCount(parent);
        for (int row = 0; row < rows; ++row)
        {
            const QModelIndex index = m_filterModel->index(row, 0, parent);
            const bool selected = parentSelected || selectionModel()->isRowSelected(row, parent);
            if (m_filterModel->itemType(index) == TorrentContentModelItem::FileType)
            {
                const int fileIndex = m_filterModel->getFileIndex(index);
                if (selected && (fileIndex >= 0) && !seen.contains(fileIndex))
                {
                    seen.insert(fileIndex);
                    result.append(fileIndex);
                }
            }
            else
            {
                visit(index, selected);
            }
        }
    };
    visit({}, false);

    return result;
}

void TorrentContentWidget::downloadSelectedFirst()
{
    const QList<int> selectedFiles = selectedFileIndexesInDisplayOrder();
    if (selectedFiles.isEmpty())
        return;

    const QList<int> currentOrder = m_model->getFileOrder();
    const QSet<int> selectedSet {selectedFiles.cbegin(), selectedFiles.cend()};

    // Selected files go to the top (keeping their current rank order, unranked ones in shown order),
    // followed by the other ranked files in their current order.
    QList<int> selectedRanked;
    QList<int> selectedUnranked;
    for (const int fileIndex : selectedFiles)
        ((currentOrder[fileIndex] > 0) ? selectedRanked : selectedUnranked).append(fileIndex);
    std::ranges::stable_sort(selectedRanked, [&currentOrder](const int left, const int right)
    {
        return currentOrder[left] < currentOrder[right];
    });

    QList<int> newOrderedFiles = selectedRanked + selectedUnranked;
    for (const int fileIndex : asConst(rankedFilesInOrder(currentOrder)))
    {
        if (!selectedSet.contains(fileIndex))
            newOrderedFiles.append(fileIndex);
    }

    m_model->setFileOrder(makeCompactOrder(currentOrder.size(), newOrderedFiles));
}

void TorrentContentWidget::downloadSelectedLast()
{
    const QList<int> selectedFiles = selectedFileIndexesInDisplayOrder();
    if (selectedFiles.isEmpty())
        return;

    const QList<int> currentOrder = m_model->getFileOrder();
    const QSet<int> selectedSet {selectedFiles.cbegin(), selectedFiles.cend()};

    // Other ranked files keep their order, selected files are appended after them.
    QList<int> newOrderedFiles;
    for (const int fileIndex : asConst(rankedFilesInOrder(currentOrder)))
    {
        if (!selectedSet.contains(fileIndex))
            newOrderedFiles.append(fileIndex);
    }
    newOrderedFiles.append(selectedFiles);

    m_model->setFileOrder(makeCompactOrder(currentOrder.size(), newOrderedFiles));
}

void TorrentContentWidget::rankSelectedByShownOrder()
{
    const QList<int> selectedFiles = selectedFileIndexesInDisplayOrder();
    if (selectedFiles.isEmpty())
        return;

    // Selected files get consecutive ranks in the order they are shown, after all other ranked files.
    QList<int> order = m_model->getFileOrder();
    const QSet<int> selectedSet {selectedFiles.cbegin(), selectedFiles.cend()};
    int maxRank = 0;
    for (int i = 0; i < order.size(); ++i)
    {
        if (!selectedSet.contains(i))
            maxRank = std::max(maxRank, order[i]);
    }

    for (const int fileIndex : selectedFiles)
        order[fileIndex] = (maxRank < std::numeric_limits<int>::max()) ? ++maxRank : maxRank;

    m_model->setFileOrder(order);
}

void TorrentContentWidget::clearSelectedOrder()
{
    QList<int> order = m_model->getFileOrder();
    for (const int fileIndex : asConst(selectedFileIndexesInDisplayOrder()))
        order[fileIndex] = 0;

    m_model->setFileOrder(order);
}

void TorrentContentWidget::setSelectedOrder(const int order)
{
    QList<int> fileOrder = m_model->getFileOrder();
    for (const int fileIndex : asConst(selectedFileIndexesInDisplayOrder()))
        fileOrder[fileIndex] = order;

    m_model->setFileOrder(fileOrder);
}

void TorrentContentWidget::setSelectedCustomOrder()
{
    const QList<int> selectedFiles = selectedFileIndexesInDisplayOrder();
    if (selectedFiles.isEmpty())
        return;

    // Suggest the current position if all selected files share it
    const QList<int> fileOrder = m_model->getFileOrder();
    const int firstOrder = fileOrder[selectedFiles.first()];
    const bool sameOrder = std::ranges::all_of(selectedFiles, [&fileOrder, firstOrder](const int fileIndex)
    {
        return fileOrder[fileIndex] == firstOrder;
    });
    const int suggestedOrder = (sameOrder && (firstOrder > 0)) ? firstOrder : 1;

    bool ok = false;
    const int order = QInputDialog::getInt(this, tr("Download order")
            , tr("Position in the download order (files with a lower number are downloaded first):")
            , suggestedOrder, 1, std::numeric_limits<int>::max(), 1, &ok);
    if (ok)
        setSelectedOrder(order);
}

void TorrentContentWidget::setSelectedSequential(const bool sequential)
{
    QList<bool> flags = m_model->getFileSequentialFlags();
    for (const int fileIndex : asConst(selectedFileIndexesInDisplayOrder()))
        flags[fileIndex] = sequential;

    m_model->setFileSequentialFlags(flags);
}

void TorrentContentWidget::openSelectedFile()
{
    const QModelIndexList selectedIndexes = selectionModel()->selectedRows(0);
    if (selectedIndexes.size() != 1)
        return;
    openItem(selectedIndexes.first());
}

void TorrentContentWidget::setModel([[maybe_unused]] QAbstractItemModel *model)
{
    Q_ASSERT_X(false, Q_FUNC_INFO, "Changing the model of TorrentContentWidget is not allowed.");
}

QModelIndex TorrentContentWidget::currentNameCell() const
{
    const QModelIndex current = currentIndex();
    if (!current.isValid())
    {
        Q_ASSERT(false);
        return {};
    }

    return current.siblingAtColumn(TorrentContentModelItem::COL_NAME);
}

void TorrentContentWidget::displayColumnHeaderMenu()
{
    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setToolTipsVisible(true);

    if (m_columnsVisibilityMode == ColumnsVisibilityMode::Editable)
    {
        menu->setTitle(tr("Column visibility"));
        for (int i = 0; i < TorrentContentModelItem::NB_COL; ++i)
        {
            const auto columnName = model()->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
            QAction *action = menu->addAction(columnName, this, [this, i](bool checked)
            {
                setColumnHidden(i, !checked);

                if (checked && (columnWidth(i) <= 5))
                    resizeColumnToContents(i);

                emit stateChanged();
            });
            action->setCheckable(true);
            action->setChecked(!isColumnHidden(i));

            if (i == TorrentContentModelItem::COL_NAME)
                action->setEnabled(false);
        }

        menu->addSeparator();
    }

    QAction *resizeAction = menu->addAction(tr("Resize columns"), this, [this]()
    {
        for (int i = 0, count = header()->count(); i < count; ++i)
        {
            if (!isColumnHidden(i))
                resizeColumnToContents(i);
        }

        emit stateChanged();
    });
    resizeAction->setToolTip(tr("Resize all non-hidden columns to the size of their contents"));

    menu->popup(QCursor::pos());
}

void TorrentContentWidget::displayContextMenu()
{
    const QModelIndexList selectedRows = selectionModel()->selectedRows(0);
    if (selectedRows.empty())
        return;

    QMenu *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);

    if (selectedRows.size() == 1)
    {
        const QModelIndex index = selectedRows[0];

        if (!contentHandler()->actualStorageLocation().isEmpty())
        {
            menu->addAction(UIThemeManager::instance()->getIcon(u"folder-documents"_s), tr("Open")
                    , this, [this, index]() { openItem(index); });
            menu->addAction(UIThemeManager::instance()->getIcon(u"directory"_s), tr("Open containing folder")
                    , this, [this, index]() { openParentFolder(index); });
            menu->addAction(UIThemeManager::instance()->getIcon(u"edit-copy"_s), tr("Copy path")
                    , this, [this, index]() { copyFullPath(index); });
        }
        menu->addAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Rename...")
                , this, &TorrentContentWidget::renameSelectedFile);
    }

    menu->addAction(UIThemeManager::instance()->getIcon(u"edit-rename"_s), tr("Batch rename...")
            , this, &TorrentContentWidget::batchRenameFiles);
    menu->addSeparator();

    const QList<int> selectedFiles = selectedFileIndexesInDisplayOrder();

    QMenu *orderMenu = menu->addMenu(tr("Download order"));
    orderMenu->setToolTipsVisible(true);
    orderMenu->addAction(tr("Download first"), this, &TorrentContentWidget::downloadSelectedFirst)
            ->setToolTip(tr("Move the selected files to the top of the download order"));
    orderMenu->addAction(tr("Download last"), this, &TorrentContentWidget::downloadSelectedLast)
            ->setToolTip(tr("Move the selected files to the bottom of the download order"));
    orderMenu->addSeparator();
    const QList<int> fileOrder = m_model->getFileOrder();
    for (int position = 1; position <= 10; ++position)
    {
        QAction *positionAction = orderMenu->addAction(tr("Position %1").arg(position), this, [this, position]
        {
            setSelectedOrder(position);
        });
        positionAction->setCheckable(true);
        positionAction->setChecked(!selectedFiles.isEmpty() && std::ranges::all_of(selectedFiles
                , [&fileOrder, position](const int fileIndex) { return fileOrder.value(fileIndex) == position; }));
    }
    orderMenu->addAction(tr("Custom position..."), this, &TorrentContentWidget::setSelectedCustomOrder);
    orderMenu->addSeparator();
    orderMenu->addAction(tr("By shown file order"), this, &TorrentContentWidget::rankSelectedByShownOrder)
            ->setToolTip(tr("Rank the selected files in the order they are shown, after the files that are already ranked"));
    orderMenu->addAction(tr("Remove from download order"), this, &TorrentContentWidget::clearSelectedOrder);

    const QList<bool> sequentialFlags = m_model->getFileSequentialFlags();
    const bool allSequential = !selectedFiles.isEmpty() && std::ranges::all_of(selectedFiles
            , [&sequentialFlags](const int fileIndex) { return sequentialFlags.value(fileIndex); });
    QAction *sequentialAction = menu->addAction(tr("Download in sequential order"), this, [this](const bool checked)
    {
        setSelectedSequential(checked);
    });
    sequentialAction->setCheckable(true);
    sequentialAction->setChecked(allSequential);

    const QList<BitTorrent::DownloadPriority> filePriorities = m_model->contentHandler()->filePriorities();
    const bool allIgnored = !selectedFiles.isEmpty() && std::ranges::all_of(selectedFiles, [&filePriorities](const int fileIndex)
    {
        return filePriorities.value(fileIndex) == BitTorrent::DownloadPriority::Ignored;
    });
    QAction *ignoreAction = menu->addAction(tr("Do not download"), this, [this](const bool checked)
    {
        setSelectedWanted(!checked);
    });
    ignoreAction->setCheckable(true);
    ignoreAction->setChecked(allIgnored);

    // The selected torrent might have disappeared during exec()
    // so we just close menu when an appropriate model is reset
    connect(model(), &QAbstractItemModel::modelAboutToBeReset, menu, [menu]()
    {
        menu->setActiveAction(nullptr);
        menu->close();
    });

    menu->popup(QCursor::pos());
}

void TorrentContentWidget::openItem(const QModelIndex &index) const
{
    if (!index.isValid())
        return;

    m_model->contentHandler()->flushCache();  // Flush data
    Utils::Gui::openPath(getFullPath(index));
}

void TorrentContentWidget::openParentFolder(const QModelIndex &index)
{
    const Path path = getFullPath(index);
    m_model->contentHandler()->flushCache();  // Flush data
#ifdef Q_OS_MACOS
    MacUtils::openFiles({path});
#else
    Utils::Gui::openFolderSelect(path);
#endif
}

void TorrentContentWidget::copyFullPath(const QModelIndex &index)
{
    const Path path = getFullPath(index);
    QApplication::clipboard()->setText(path.toString());
}

Path TorrentContentWidget::getFullPath(const QModelIndex &index) const
{
    const auto *contentHandler = m_model->contentHandler();
    if (const int fileIdx = getFileIndex(index); fileIdx >= 0)
    {
        const Path fullPath = contentHandler->actualStorageLocation() / contentHandler->actualFilePath(fileIdx);
        return fullPath;
    }

    // folder type
    const Path fullPath = contentHandler->actualStorageLocation() / getItemPath(index);
    return fullPath;
}

void TorrentContentWidget::onItemDoubleClicked(const QModelIndex &index)
{
    const auto *contentHandler = m_model->contentHandler();
    Q_ASSERT(contentHandler && contentHandler->hasMetadata());

    if (!contentHandler || !contentHandler->hasMetadata()) [[unlikely]]
        return;

    if (m_doubleClickAction == DoubleClickAction::Rename)
        renameSelectedFile();
    else
        openItem(index);
}

void TorrentContentWidget::expandRecursively()
{
    QModelIndex currentIndex;
    while (model()->rowCount(currentIndex) == 1)
    {
        currentIndex = model()->index(0, 0, currentIndex);
        setExpanded(currentIndex, true);
    }
}

void TorrentContentWidget::wheelEvent(QWheelEvent *event)
{
    if (event->modifiers() & Qt::ShiftModifier)
    {
        // Shift + scroll = horizontal scroll
        event->accept();
        QWheelEvent scrollHEvent {event->position(), event->globalPosition()
                    , event->pixelDelta(), event->angleDelta().transposed(), event->buttons()
                    , event->modifiers(), event->phase(), event->inverted(), event->source()};
        QTreeView::wheelEvent(&scrollHEvent);
        return;
    }

    QTreeView::wheelEvent(event);  // event delegated to base class
}

void TorrentContentWidget::rowsInserted(const QModelIndex &parent, int start, int end)
{
    QTreeView::rowsInserted(parent, start, end);

    // Expand all parents if the parent(s) of the node are not expanded.
    QModelIndex p = parent;
    while (p.isValid())
    {
        if (!isExpanded(p))
            expand(p);
        p = model()->parent(p);
    }
}
