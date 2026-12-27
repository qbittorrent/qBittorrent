// SPDX-License-Identifier: GPL-2.0-or-later
#include "desktopstyle.h"

#include <memory>

#include <QApplication>
#include <QMetaProperty>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWidget>
#include <QShortcut>

#include "gui/uithememanager.h"
#include "ui_optionsdialog.h"

using namespace Qt::Literals::StringLiterals;

namespace
{
    // Use the same icons as the list widget, including platform icon theme overrides.
    class PageIcons final : public QQuickImageProvider
    {
    public:
        PageIcons()
            : QQuickImageProvider(QQuickImageProvider::Pixmap)
        {
        }

        QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override
        {
            const QPixmap pixmap = icons.value(id.toInt()).pixmap(requestedSize.isValid() ? requestedSize : QSize(18, 18));
            if (size)
                *size = pixmap.size();
            return pixmap;
        }

        QList<QIcon> icons;
    };

    bool loadView(QQuickWidget *view, const QString &name, QVariantMap properties)
    {
        view->setObjectName(u"material"_s + name);
        view->setResizeMode(QQuickWidget::SizeRootObjectToView);
        view->setFocusPolicy(Qt::StrongFocus);
        properties.insert(u"rightToLeft"_s, view->isRightToLeft());
        view->setInitialProperties(properties);
        view->setSource(QUrl(u"qrc:/desktopstyle/%1.qml"_s.arg(name)));
        if ((view->status() != QQuickWidget::Ready) || !view->rootObject())
            return false;

        const auto updatePalette = [view]
        {
            const QColor base = qApp->palette().color(QPalette::Base);
            view->setClearColor(base);
            view->rootObject()->setProperty("dark", base.lightness() < 127);
            view->rootObject()->setProperty("surface", base);
        };
        updatePalette();
        QObject::connect(UIThemeManager::instance(), &UIThemeManager::themeChanged, view, updatePalette);
        return true;
    }

    // Keep the existing form as the source of truth for Apply, Cancel and validation.
    template <typename Widget, typename Signal, typename Setter>
    void bind(QQuickItem *root, const char *name, Widget *widget, Signal signal, Setter setter)
    {
        const QMetaObject *meta = root->metaObject();
        const QMetaProperty property = meta->property(meta->indexOfProperty(name));
        QMetaObject::connect(root, property.notifySignal(), widget, [root, property, setter]
        {
            setter(property.read(root).toInt());
        });
        QObject::connect(widget, signal, root, [root, property](const auto value)
        {
            property.write(root, value);
        });
    }

    int minutes(const QTime time)
    {
        return (time.hour() * 60) + time.minute();
    }

    void bindTime(QQuickItem *root, const char *name, QTimeEdit *edit)
    {
        const QMetaObject *meta = root->metaObject();
        const QMetaProperty property = meta->property(meta->indexOfProperty(name));
        QMetaObject::connect(root, property.notifySignal(), edit, [root, property, edit]
        {
            const int value = property.read(root).toInt();
            edit->setTime(QTime(value / 60, value % 60));
        });
        QObject::connect(edit, &QTimeEdit::timeChanged, root, [root, property](const QTime time)
        {
            property.write(root, minutes(time));
        });
    }
}

void DesktopStyle::installOptions(Ui::OptionsDialog *ui)
{
    auto *pages = ui->tabSelection;
    auto *group = ui->groupBoxSchedule;
    auto *days = ui->comboBoxScheduleDays;
    auto *dialog = ui->hsplitter->parentWidget();

    // Share one engine for the two views. The splitter owns both views after installation.
    auto engine = std::make_unique<QQmlEngine>(dialog);
    auto navigation = std::make_unique<QQuickWidget>(engine.get(), dialog);
    auto schedule = std::make_unique<QQuickWidget>(engine.get(), group->parentWidget());
    auto *provider = new PageIcons;
    engine->addImageProvider(u"qbt"_s, provider);

    QList<int> rows;
    QStringList labels;
    QStringList icons;
    for (int i = 0; i < pages->count(); ++i)
    {
        const QListWidgetItem *item = pages->item(i);
        if (item->isHidden())
            continue;

        rows.append(i);
        labels.append(item->text());
        icons.append(u"image://qbt/%1"_s.arg(provider->icons.size()));
        provider->icons.append(item->icon());
    }

    QStringList dayNames;
    for (int i = 0; i < days->count(); ++i)
        dayNames.append(days->itemText(i));

    // If a QML module is missing, leave the original widgets in their layouts.
    if (!loadView(navigation.get(), u"Navigation"_s, {
        {u"labels"_s, labels},
        {u"icons"_s, icons},
        {u"currentIndex"_s, qMax(0, rows.indexOf(pages->currentRow()))}
    }))
        return;

    if (!loadView(schedule.get(), u"Schedule"_s, {
        {u"title"_s, group->title().remove(u'&')},
        {u"fromLabel"_s, ui->label_6->text()},
        {u"toLabel"_s, ui->label_17->text()},
        {u"whenLabel"_s, ui->label_18->text()},
        {u"days"_s, dayNames},
        {u"dayIndex"_s, days->currentIndex()},
        {u"scheduled"_s, group->isChecked()},
        {u"startMinutes"_s, minutes(ui->timeEditScheduleFrom->time())},
        {u"endMinutes"_s, minutes(ui->timeEditScheduleTo->time())}
    }))
        return;

    // Give the upload and download limits equal space above the time fields.
    const auto arrangeLimits = [](QGridLayout *grid, QSpacerItem *spacer, QLabel *upload, QSpinBox *up
            , QLabel *download, QSpinBox *down)
    {
        grid->removeItem(spacer);
        delete spacer;
        grid->removeWidget(upload);
        grid->removeWidget(download);
        grid->removeWidget(up);
        grid->removeWidget(down);
        grid->addWidget(upload, 0, 1);
        grid->addWidget(download, 0, 2);
        grid->addWidget(up, 1, 1);
        grid->addWidget(down, 1, 2);
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(2, 1);
        grid->setHorizontalSpacing(12);
        up->setMinimumHeight(36);
        down->setMinimumHeight(36);
    };
    arrangeLimits(ui->rateLimitBoxLayout, ui->horizontalSpacer, ui->label_10, ui->spinUploadLimit
            , ui->label_11, ui->spinDownloadLimit);
    arrangeLimits(ui->gridLayout_6, ui->horizontalSpacer_5, ui->label_13, ui->spinUploadLimitAlt
            , ui->label_14, ui->spinDownloadLimitAlt);

    auto *list = navigation->rootObject();
    const QMetaObject *meta = list->metaObject();
    const QMetaProperty current = meta->property(meta->indexOfProperty("currentIndex"));
    QMetaObject::connect(list, current.notifySignal(), pages, [pages, list, rows, current]
    {
        pages->setCurrentRow(rows.value(current.read(list).toInt(), 0));
    });
    QObject::connect(pages, &QListWidget::currentRowChanged, list, [list, rows, current](const int row)
    {
        current.write(list, rows.indexOf(row));
    });

    auto *editor = schedule->rootObject();
    bind(editor, "scheduled", group, &QGroupBox::toggled, [group](const int value) { group->setChecked(value); });
    bind(editor, "dayIndex", days, &QComboBox::currentIndexChanged, [days](const int value) { days->setCurrentIndex(value); });
    bindTime(editor, "startMinutes", ui->timeEditScheduleFrom);
    bindTime(editor, "endMinutes", ui->timeEditScheduleTo);

    const auto fitHeight = [editor, view = schedule.get()]
    {
        view->setFixedHeight(qCeil(editor->implicitHeight()));
    };
    QObject::connect(editor, &QQuickItem::implicitHeightChanged, schedule.get(), fitHeight);
    fitHeight();
    schedule->setMinimumWidth(220);
    navigation->setMinimumWidth(124);
    navigation->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Ignored);

    ui->hsplitter->replaceWidget(0, navigation.get());
    pages->setParent(dialog);
    pages->hide();
    delete ui->gridLayout_6->replaceWidget(group, schedule.get());
    group->hide();
    QWidget::setTabOrder(ui->spinDownloadLimitAlt, schedule.get());
    const QKeySequence mnemonic = QKeySequence::mnemonic(group->title());
    if (!mnemonic.isEmpty())
    {
        auto *shortcut = new QShortcut(mnemonic, schedule.get());
        shortcut->setContext(Qt::WindowShortcut);
        QObject::connect(shortcut, &QShortcut::activated, group, [group] { group->setChecked(!group->isChecked()); });
    }

    navigation.release();
    schedule.release();
    engine.release();
}
