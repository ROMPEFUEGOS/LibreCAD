/****************************************************************************
**
** This file is part of the LibreCAD project, a 2D CAD program
**
** Copyright (C) 2026 LibreCAD.org
**
** This program is free software; you can redistribute it and/or
** modify it under the terms of the GNU General Public License
** as published by the Free Software Foundation; either version 2
** of the License, or (at your option) any later version.
**
** This program is distributed in the hope that it will be useful,
** but WITHOUT ANY WARRANTY; without even the implied warranty of
** MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
** GNU General Public License for more details.
**
**********************************************************************/

// Drawing Preferences lists the drawing's line types as they are: the ones the
// drawing defines first, the built-ins it leaves alone second, each with its
// own picture.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QLineEdit>
#include <QPalette>
#include <QPixmap>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTabWidget>
#include <QTreeWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidgetItem>
#include <QVariant>
#include <QWidget>

#include "lc_actiontestsupport.h"
#include "lc_dlgexportlinetypes.h"
#include "lc_dlglinetypeeditor.h"
#include "lc_dlgloadlinetypes.h"
#include "lc_linetype.h"
#include "lc_linetypelist.h"
#include "lc_linetypenames.h"
#include "lc_linetypestab.h"
#include "qg_dlgoptionsdrawing.h"
#include "qg_linetypebox.h"
#include "rs.h"
#include "rs_color.h"
#include "rs_filterdxfrw.h"
#include "rs_graphic.h"
#include "rs_line.h"
#include "rs_pen.h"

namespace {

void addLineType(RS_Graphic& graphic, const QString& name, const std::vector<double>& pattern,
                 const QString& description = QString()) {
    auto* entry = new LC_LineType(name);
    entry->pattern = pattern;
    entry->description = description;
    entry->origin = LC_LineType::Origin::Imported;
    graphic.addLineType(entry);
}

struct LitRun {
    int start;
    int length;
};

qreal pixelRatio(const QImage& image) {
    return image.devicePixelRatio() > 0.0 ? image.devicePixelRatio() : 1.0;
}

void skipUnlessWholePixelRatio(const QImage& image) {
    const qreal ratio = pixelRatio(image);
    if (std::abs(ratio - qRound(ratio)) > 0.001) {
        SKIP("the picture is not drawn in whole device pixels");
    }
}

int logicalWidth(const QImage& image) {
    return qRound(image.width() / pixelRatio(image));
}

std::vector<LitRun> litRuns(const QImage& image) {
    const qreal ratio = pixelRatio(image);
    std::vector<LitRun> runs;
    const int y = image.height() / 2;
    int x = 0;
    while (x < image.width()) {
        while (x < image.width() && image.pixelColor(x, y).alpha() <= 32) {
            ++x;
        }
        const int start = x;
        while (x < image.width() && image.pixelColor(x, y).alpha() > 32) {
            ++x;
        }
        if (x > start) {
            const int logicalStart = qRound(start / ratio);
            const int logicalEnd = qRound(x / ratio);
            runs.push_back({logicalStart, logicalEnd - logicalStart});
        }
    }
    return runs;
}

QImage iconImage(const QIcon& icon, const QSize& size) {
    return icon.pixmap(size).toImage().convertToFormat(QImage::Format_ARGB32);
}

QTreeWidget* lineTypesTree(QWidget& widget) {
    auto* tab = widget.findChild<LC_LineTypesTab*>();
    REQUIRE(tab != nullptr);
    auto* tree = tab->findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(tree != nullptr);
    return tree;
}

QTreeWidgetItem* groupByText(QTreeWidget* tree, const QString& text) {
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = tree->topLevelItem(i);
        if (item->text(0) == text) {
            return item;
        }
    }
    return nullptr;
}

QTreeWidgetItem* childByText(QTreeWidgetItem* parent, const QString& text) {
    for (int i = 0; i < parent->childCount(); ++i) {
        QTreeWidgetItem* child = parent->child(i);
        if (child->text(0) == text) {
            return child;
        }
    }
    return nullptr;
}

std::vector<LC_LineType> builtInEntriesOf(const LC_LineTypeList& list) {
    std::vector<LC_LineType> result;
    for (unsigned i = 0; i < list.count(); ++i) {
        const LC_LineType* entry = list.at(i);
        if (entry == nullptr || QG_LineTypeBox::isDrawingEntry(*entry)) {
            continue;
        }
        const RS2::LineType type = LC_LineTypeNames::nameToLineType(entry->name);
        if (type != RS2::LineByLayer && type != RS2::LineByBlock) {
            result.push_back(*entry);
        }
    }
    return result;
}

LC_LineType pendingEntry(const QString& name, const std::vector<double>& pattern,
                         const QString& description = QString()) {
    LC_LineType entry(name);
    entry.pattern = pattern;
    entry.description = description;
    entry.origin = LC_LineType::Origin::Imported;
    entry.hasImportedRecord = false;
    return entry;
}

void pressOk(QWidget& dialog) {
    auto* buttons = dialog.findChild<QDialogButtonBox*>(QStringLiteral("buttonBox"));
    REQUIRE(buttons != nullptr);
    buttons->button(QDialogButtonBox::Ok)->click();
}

} // namespace

TEST_CASE("Drawing Preferences shows a line types tab after Dimensions",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    QG_DlgOptionsDrawing dialog;

    auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("tabWidget"));
    REQUIRE(tabs != nullptr);
    auto* unitsPage = dialog.findChild<QWidget*>(QStringLiteral("tabUnits"));
    auto* gridPage = dialog.findChild<QWidget*>(QStringLiteral("tabGrid"));
    auto* dimsPage = dialog.findChild<QWidget*>(QStringLiteral("tabDims"));
    REQUIRE(unitsPage != nullptr);
    REQUIRE(gridPage != nullptr);
    REQUIRE(dimsPage != nullptr);

    CHECK(tabs->indexOf(unitsPage) == 1);
    CHECK(tabs->indexOf(gridPage) == 2);
    CHECK(tabs->indexOf(dimsPage) == 3);
    CHECK(tabs->widget(3) == dimsPage);

    const int lineTypesIndex = tabs->indexOf(dimsPage) + 1;
    REQUIRE(lineTypesIndex > 0);
    auto* lineTypesPage = qobject_cast<LC_LineTypesTab*>(tabs->widget(lineTypesIndex));
    CHECK(lineTypesPage != nullptr);
    CHECK(tabs->tabText(lineTypesIndex) == QStringLiteral("&Line Types"));
}

TEST_CASE("The line types tab lists the drawing's line types and the built-ins",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0}, QStringLiteral("Tab marks"));
    addLineType(graphic, QStringLiteral("VENDOR_DASHDOT"), {20.0, -5.0, 0.0, -5.0});
    addLineType(graphic, QStringLiteral("DASHED"), {25.0, -10.0});

    QG_DlgOptionsDrawing dialog;
    dialog.setGraphic(&graphic);
    QTreeWidget* tree = lineTypesTree(dialog);

    REQUIRE(tree->topLevelItemCount() == 2);
    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    QTreeWidgetItem* builtInGroup = tree->topLevelItem(1);
    CHECK(drawingGroup->text(0) == QStringLiteral("This drawing"));
    CHECK(builtInGroup->text(0) == QStringLiteral("Built-in"));

    REQUIRE(drawingGroup->childCount() == 3);
    CHECK(drawingGroup->child(0)->text(0) == QStringLiteral("DASHED"));
    CHECK(drawingGroup->child(1)->text(0) == QStringLiteral("VENDOR_DASHDOT"));
    CHECK(drawingGroup->child(2)->text(0) == QStringLiteral("VENDOR_TAB"));
    CHECK(drawingGroup->child(0)->text(2).isEmpty());
    CHECK(drawingGroup->child(1)->text(2).isEmpty());
    CHECK(drawingGroup->child(2)->text(2) == QStringLiteral("Tab marks"));

    const std::vector<LC_LineType> expected = builtInEntriesOf(graphic.getLineTypeList());
    REQUIRE(builtInGroup->childCount() == static_cast<int>(expected.size()));
    for (int i = 0; i < builtInGroup->childCount(); ++i) {
        CHECK(builtInGroup->child(i)->text(0) == expected.at(static_cast<std::size_t>(i)).name);
    }
    REQUIRE(builtInGroup->childCount() > 0);
    CHECK(builtInGroup->child(0)->text(0) == QStringLiteral("CONTINUOUS"));
    CHECK(childByText(builtInGroup, QStringLiteral("DASHED")) == nullptr);
    CHECK(childByText(builtInGroup, QStringLiteral("VENDOR_TAB")) == nullptr);
    CHECK(childByText(builtInGroup, QStringLiteral("VENDOR_DASHDOT")) == nullptr);
}

TEST_CASE("Line type rows have the selection and edit behavior of a list",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0}, QStringLiteral("Tab marks"));

    QG_DlgOptionsDrawing dialog;
    dialog.setGraphic(&graphic);
    QTreeWidget* tree = lineTypesTree(dialog);
    REQUIRE(tree->topLevelItemCount() == 2);

    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* group = tree->topLevelItem(i);
        CHECK((group->flags() & Qt::ItemIsSelectable) == 0);
        CHECK((group->flags() & Qt::ItemIsEditable) == 0);
        CHECK(tree->isFirstColumnSpanned(tree->indexOfTopLevelItem(group), QModelIndex()));
    }

    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    REQUIRE(drawingGroup->childCount() == 1);
    QTreeWidgetItem* entry = drawingGroup->child(0);
    CHECK((entry->flags() & Qt::ItemIsSelectable) != 0);
    CHECK((entry->flags() & Qt::ItemIsEditable) == 0);
    CHECK(entry->data(0, Qt::UserRole).toString() == QStringLiteral("VENDOR_TAB"));
}

TEST_CASE("A millimeter drawing shows line types at full size", "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    graphic.setUnit(RS2::Millimeter);
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0}, QStringLiteral("Tab marks"));

    QG_DlgOptionsDrawing dialog;
    dialog.setGraphic(&graphic);
    QTreeWidget* tree = lineTypesTree(dialog);
    REQUIRE(tree->topLevelItemCount() == 2);
    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    QTreeWidgetItem* builtInGroup = tree->topLevelItem(1);

    const QSize iconSize = tree->iconSize();
    QTreeWidgetItem* tabItem = childByText(drawingGroup, QStringLiteral("VENDOR_TAB"));
    REQUIRE(tabItem != nullptr);
    const QImage tabImage = iconImage(tabItem->icon(1), iconSize);
    skipUnlessWholePixelRatio(tabImage);
    const std::vector<LitRun> tabRuns = litRuns(tabImage);
    REQUIRE(!tabRuns.empty());
    CHECK(tabRuns.front().start == 0);
    CHECK(std::abs(tabRuns.front().length - 10) <= 1);

    const QStringList sizes = {QStringLiteral("DASHED2"), QStringLiteral("DASHED"),
                               QStringLiteral("DASHEDX2")};
    int previousLength = -1;
    for (const QString& name : sizes) {
        QTreeWidgetItem* item = childByText(builtInGroup, name);
        INFO("built-in row: " << name.toStdString());
        REQUIRE(item != nullptr);
        const QImage image = iconImage(item->icon(1), iconSize);
        skipUnlessWholePixelRatio(image);
        const std::vector<LitRun> runs = litRuns(image);
        REQUIRE(!runs.empty());
        CHECK(runs.front().start == 0);
        CHECK(runs.front().length > previousLength);
        previousLength = runs.front().length;
    }

    QTreeWidgetItem* continuousItem = builtInGroup->child(0);
    REQUIRE(continuousItem != nullptr);
    CHECK(continuousItem->text(0) == QStringLiteral("CONTINUOUS"));
    const QImage continuousImage = iconImage(continuousItem->icon(1), iconSize);
    skipUnlessWholePixelRatio(continuousImage);
    const std::vector<LitRun> continuousRuns = litRuns(continuousImage);
    REQUIRE(continuousRuns.size() == 1);
    CHECK(continuousRuns.front().start == 0);
    CHECK(continuousRuns.front().length == logicalWidth(continuousImage));
}

TEST_CASE("A redefined built-in shows its own dashes", "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    graphic.setUnit(RS2::Millimeter);
    addLineType(graphic, QStringLiteral("DASHED"), {25.0, -10.0});

    QG_DlgOptionsDrawing dialog;
    dialog.setGraphic(&graphic);
    QTreeWidget* tree = lineTypesTree(dialog);
    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    QTreeWidgetItem* dashedItem = childByText(drawingGroup, QStringLiteral("DASHED"));
    REQUIRE(dashedItem != nullptr);

    const QSize iconSize = tree->iconSize();
    const QImage dashedImage = iconImage(dashedItem->icon(1), iconSize);
    skipUnlessWholePixelRatio(dashedImage);
    const LC_LineTypeNames::BuiltinMetric* seed =
        LC_LineTypeNames::builtinMetric(RS2::DashLine);
    REQUIRE(seed != nullptr);
    const QImage seedImage = iconImage(
        QG_LineTypeBox::patternIcon(seed->pattern, 96.0 / 100.0, iconSize,
                                    pixelRatio(dashedImage), dialog.palette()),
        iconSize);
    CHECK(dashedImage != seedImage);
}

TEST_CASE("An inch drawing shows the same line type in its own units",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic inchGraphic;
    inchGraphic.initForNewDocument();
    inchGraphic.setUnit(RS2::Inch);
    addLineType(inchGraphic, QStringLiteral("VENDOR_TAB"), {0.5, -0.25});
    QG_DlgOptionsDrawing inchDialog;
    inchDialog.setGraphic(&inchGraphic);
    QTreeWidget* inchTree = lineTypesTree(inchDialog);
    QTreeWidgetItem* inchItem =
        childByText(inchTree->topLevelItem(0), QStringLiteral("VENDOR_TAB"));
    REQUIRE(inchItem != nullptr);
    const QImage inchImage = iconImage(inchItem->icon(1), inchTree->iconSize());
    skipUnlessWholePixelRatio(inchImage);
    const std::vector<LitRun> inchRuns = litRuns(inchImage);
    REQUIRE(!inchRuns.empty());
    const double expected = 0.5 * 96.0 / (100.0 / 25.4);
    CHECK(inchRuns.front().start == 0);
    CHECK(std::abs(inchRuns.front().length - expected) <= 1.0);

    RS_Graphic noneGraphic;
    noneGraphic.initForNewDocument();
    noneGraphic.setUnit(RS2::None);
    addLineType(noneGraphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
    QG_DlgOptionsDrawing noneDialog;
    noneDialog.setGraphic(&noneGraphic);
    QTreeWidget* noneTree = lineTypesTree(noneDialog);
    QTreeWidgetItem* noneItem =
        childByText(noneTree->topLevelItem(0), QStringLiteral("VENDOR_TAB"));
    REQUIRE(noneItem != nullptr);
    const QImage noneImage = iconImage(noneItem->icon(1), noneTree->iconSize());
    skipUnlessWholePixelRatio(noneImage);
    const std::vector<LitRun> noneRuns = litRuns(noneImage);
    REQUIRE(!noneRuns.empty());
    CHECK(noneRuns.front().length == 10);
}

TEST_CASE("patternIcon lays out dashes at a physical scale", "[gui][linetype][dialog]") {
    (void)lc::test::application();
    QWidget widget;
    const QSize iconSize(96, 14);
    const qreal ratio = widget.devicePixelRatioF();
    const auto pictureOf = [&widget, &iconSize, ratio](const std::vector<double>& pattern,
                                                       const double pixelsPerUnit) {
        return iconImage(
            QG_LineTypeBox::patternIcon(pattern, pixelsPerUnit, iconSize, ratio,
                                        widget.palette()),
            iconSize);
    };

    SECTION("a period that fits the width") {
        const QImage image = pictureOf({10.0, -5.0}, 2.0);
        skipUnlessWholePixelRatio(image);
        const std::vector<LitRun> runs = litRuns(image);
        // The dash the right edge would cut at 90 is left out.
        REQUIRE(runs.size() == 3);
        CHECK(runs.at(0).start == 0);
        CHECK(runs.at(0).length == 20);
        CHECK(runs.at(1).start == 30);
        CHECK(runs.at(1).length == 20);
        CHECK(runs.at(2).start == 60);
        CHECK(runs.at(2).length == 20);

        const qreal imageRatio = pixelRatio(image);
        const int middleColumn = qRound(3.0 * imageRatio);
        int firstLit = image.height();
        int lastLit = -1;
        for (int y = 0; y < image.height(); ++y) {
            if (image.pixelColor(middleColumn, y).alpha() > 32) {
                firstLit = std::min(firstLit, y);
                lastLit = std::max(lastLit, y);
            }
        }
        REQUIRE(lastLit >= firstLit);
        CHECK(lastLit - firstLit + 1 == qRound(3.0 * imageRatio));
        CHECK(qRound(firstLit / imageRatio) == (iconSize.height() - 3) / 2);
    }

    SECTION("a period wider than the width") {
        const QImage image = pictureOf({100.0, -50.0}, 2.0);
        skipUnlessWholePixelRatio(image);
        const std::vector<LitRun> runs = litRuns(image);
        REQUIRE(runs.size() == 1);
        CHECK(runs.front().start == 0);
        CHECK(runs.front().length == 64);
    }

    SECTION("a dash the right edge would cut does not read as a dot") {
        // One period takes 92 of the 96 pixels: the next dash would show as a
        // 4-pixel piece.
        const QImage image = pictureOf({64.0, -32.0}, 0.96);
        skipUnlessWholePixelRatio(image);
        const std::vector<LitRun> runs = litRuns(image);
        REQUIRE(runs.size() == 1);
        CHECK(runs.front().start == 0);
        CHECK(runs.front().length == 61);
    }

    SECTION("a pattern smaller than the minimum segment") {
        const QImage image = pictureOf({0.1, -0.1}, 2.0);
        skipUnlessWholePixelRatio(image);
        const std::vector<LitRun> runs = litRuns(image);
        REQUIRE(!runs.empty());
        for (const LitRun& run : runs) {
            CHECK(run.length == 3);
        }
        CHECK(runs.front().start == 0);
    }

    SECTION("no scale shows one whole period") {
        const QImage image = pictureOf({10.0, -5.0}, 0.0);
        skipUnlessWholePixelRatio(image);
        const std::vector<LitRun> runs = litRuns(image);
        REQUIRE(runs.size() == 1);
        CHECK(runs.front().start == 0);
        CHECK(runs.front().length == 64);
    }
}

TEST_CASE("The combo list picture keeps its centred drawing area",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});

    QG_LineTypeBox box;
    box.init(&graphic.getLineTypeList(), true, false);
    const int row = box.findText(QStringLiteral("VENDOR_TAB"));
    REQUIRE(row >= 0);
    const QImage image = iconImage(box.itemIcon(row), box.iconSize());
    skipUnlessWholePixelRatio(image);

    const int width = logicalWidth(image);
    const int areaX = (width - 32) / 2;
    const std::vector<LitRun> runs = litRuns(image);
    REQUIRE(!runs.empty());
    for (const LitRun& run : runs) {
        CHECK(run.start >= areaX);
        CHECK(run.start + run.length <= areaX + 32);
    }
}

TEST_CASE("A line types tab without a drawing shows no rows",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    QG_DlgOptionsDrawing dialog;
    QTreeWidget* tree = lineTypesTree(dialog);
    CHECK(tree->topLevelItemCount() == 0);

    LC_LineTypesTab tab;
    tab.setLineTypeList(nullptr, RS2::Millimeter);
    auto* emptyTree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(emptyTree != nullptr);
    CHECK(emptyTree->topLevelItemCount() == 0);
}

TEST_CASE("A null list empties a filled line types tab", "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});

    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(tree != nullptr);
    CHECK(tree->topLevelItemCount() == 2);

    tab.setLineTypeList(nullptr, RS2::Millimeter);
    CHECK(tree->topLevelItemCount() == 0);
}


TEST_CASE("readLineTypeFile reads a line type file and rejects a missing path",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("vendor.lin"));
    QFile file(path);
    REQUIRE(file.open(QFile::WriteOnly));
    file.write("*VENDOR_TAB,Tab marks\nA,10,-5\n");
    file.close();

    QByteArray data;
    REQUIRE(LC_LineTypesTab::readLineTypeFile(path, data));
    const LC_LinFile::ReadResult result = LC_LinFile::read(data);
    REQUIRE(result.entries.size() == 1);
    CHECK(result.entries.front().name == QStringLiteral("VENDOR_TAB"));
    CHECK(result.entries.front().description == QStringLiteral("Tab marks"));
    CHECK(result.entries.front().pattern == std::vector<double>{10.0, -5.0});
    CHECK(result.issues.empty());

    QByteArray missing;
    CHECK_FALSE(LC_LineTypesTab::readLineTypeFile(dir.filePath(QStringLiteral("missing.lin")), missing));
}

TEST_CASE("The tab loads new line types into its pending list",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_DOT"), {0.0, -5.0});

    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    int changedCount = 0;
    QObject::connect(&tab, &LC_LineTypesTab::lineTypesChanged, [&changedCount]() {
        ++changedCount;
    });

    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                                  QStringLiteral("Tab marks")),
                     pendingEntry(QStringLiteral("VENDOR_DASHDOT"), {20.0, -5.0, 0.0, -5.0})});
    CHECK(tab.hasPendingEntries());
    CHECK(changedCount == 1);

    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(tree != nullptr);
    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    REQUIRE(drawingGroup != nullptr);
    CHECK(drawingGroup->text(0) == QStringLiteral("This drawing"));
    REQUIRE(drawingGroup->childCount() == 3);
    CHECK(drawingGroup->child(0)->text(0) == QStringLiteral("VENDOR_DASHDOT"));
    CHECK(drawingGroup->child(1)->text(0) == QStringLiteral("VENDOR_DOT"));
    CHECK(drawingGroup->child(2)->text(0) == QStringLiteral("VENDOR_TAB"));
    CHECK(!drawingGroup->child(0)->icon(1).isNull());
    CHECK(!drawingGroup->child(2)->icon(1).isNull());
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("VENDOR_TAB"));

    changedCount = 0;
    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {10.0, -5.0})});
    CHECK(changedCount == 1);
    drawingGroup = tree->topLevelItem(0);
    REQUIRE(drawingGroup != nullptr);
    CHECK(drawingGroup->childCount() == 3);
    changedCount = 0;
    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_DOT"), {0.0, -5.0})});
    CHECK(changedCount == 1);
    drawingGroup = tree->topLevelItem(0);
    REQUIRE(drawingGroup != nullptr);
    CHECK(drawingGroup->childCount() == 3);
}

TEST_CASE("Drawing Preferences applies loaded line types on OK only",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    {
        QG_DlgOptionsDrawing dialog;
        dialog.setGraphic(&graphic);
        auto* tab = dialog.findChild<LC_LineTypesTab*>();
        REQUIRE(tab != nullptr);
        tab->loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                                       QStringLiteral("Tab marks"))});
        pressOk(dialog);
    }

    const LC_LineType* added = graphic.findLineType(QStringLiteral("VENDOR_TAB"));
    REQUIRE(added != nullptr);
    CHECK(added->pattern == std::vector<double>{10.0, -5.0});
    CHECK(added->description == QStringLiteral("Tab marks"));
    CHECK(added->origin == LC_LineType::Origin::Imported);
    CHECK_FALSE(added->hasImportedRecord);
    CHECK(graphic.isModified());

    RS_Graphic untouched;
    untouched.initForNewDocument();
    {
        QG_DlgOptionsDrawing dialog;
        dialog.setGraphic(&untouched);
        auto* tab = dialog.findChild<LC_LineTypesTab*>();
        REQUIRE(tab != nullptr);
        tab->loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {10.0, -5.0})});
    }
    CHECK(untouched.findLineType(QStringLiteral("VENDOR_TAB")) == nullptr);
}

TEST_CASE("A loaded line type survives a DXF round trip",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    {
        QG_DlgOptionsDrawing dialog;
        dialog.setGraphic(&graphic);
        auto* tab = dialog.findChild<LC_LineTypesTab*>();
        REQUIRE(tab != nullptr);
        tab->loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                                       QStringLiteral("Tab marks"))});
        pressOk(dialog);
    }

    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("linetypes.dxf"));
    RS_FilterDXFRW filter;
    REQUIRE(filter.fileExport(graphic, path, RS2::FormatDXFRW));
    RS_Graphic reloaded;
    reloaded.initForNewDocument();
    REQUIRE(filter.fileImport(reloaded, path, RS2::FormatDXFRW));

    const LC_LineType* entry = reloaded.findLineType(QStringLiteral("VENDOR_TAB"));
    REQUIRE(entry != nullptr);
    CHECK(entry->pattern == std::vector<double>{10.0, -5.0});
    CHECK(entry->description == QStringLiteral("Tab marks"));
}

TEST_CASE("The line types tab has a load button above its list",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    LC_LineTypesTab tab;
    tab.resize(500, 400);
    tab.show();
    QApplication::processEvents();

    auto* loadButton = tab.findChild<QToolButton*>(QStringLiteral("tbLoad"));
    REQUIRE(loadButton != nullptr);
    CHECK(loadButton->toolTip() == QStringLiteral("Load line types from a file"));
    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(tree != nullptr);
    const int buttonBottom =
        loadButton->mapTo(&tab, QPoint(0, loadButton->height())).y();
    const int treeTop = tree->mapTo(&tab, QPoint(0, 0)).y();
    CHECK(buttonBottom <= treeTop);
}

TEST_CASE("Loading an existing name replaces the drawing's definition",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                QStringLiteral("Tab marks"));
    graphic.setModified(false);

    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(tree != nullptr);
    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    REQUIRE(drawingGroup != nullptr);
    QTreeWidgetItem* row = childByText(drawingGroup, QStringLiteral("VENDOR_TAB"));
    REQUIRE(row != nullptr);
    const QImage before = iconImage(row->icon(1), tree->iconSize());

    int changedCount = 0;
    QObject::connect(&tab, &LC_LineTypesTab::lineTypesChanged, [&changedCount]() {
        ++changedCount;
    });
    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {20.0, -10.0},
                                  QStringLiteral("Wider tab marks"))});
    CHECK(changedCount == 1);
    drawingGroup = tree->topLevelItem(0);
    row = childByText(drawingGroup, QStringLiteral("VENDOR_TAB"));
    REQUIRE(row != nullptr);
    CHECK(row->text(2) == QStringLiteral("Wider tab marks"));
    const QImage after = iconImage(row->icon(1), tree->iconSize());
    CHECK(before != after);

    tab.applyTo(graphic);
    const LC_LineType* changed = graphic.findLineType(QStringLiteral("VENDOR_TAB"));
    REQUIRE(changed != nullptr);
    CHECK(changed->pattern == std::vector<double>{20.0, -10.0});
    CHECK(changed->description == QStringLiteral("Wider tab marks"));
    CHECK(graphic.getLineTypeList().isModified());

    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {30.0, -15.0},
                                  QStringLiteral("Widest tab marks"))});
    tab.applyTo(graphic);
    const LC_LineType* latest = graphic.findLineType(QStringLiteral("VENDOR_TAB"));
    REQUIRE(latest != nullptr);
    CHECK(latest->pattern == std::vector<double>{30.0, -15.0});
    CHECK(latest->description == QStringLiteral("Widest tab marks"));
}

TEST_CASE("A replaced line type survives a DXF save", "[gui][linetype][dialog]") {
    (void)lc::test::application();
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    RS_Graphic source;
    source.initForNewDocument();
    addLineType(source, QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                QStringLiteral("Tab marks"));
    const QString firstPath = dir.filePath(QStringLiteral("first.dxf"));
    RS_FilterDXFRW filter;
    REQUIRE(filter.fileExport(source, firstPath, RS2::FormatDXFRW));

    RS_Graphic graphic;
    graphic.initForNewDocument();
    REQUIRE(filter.fileImport(graphic, firstPath, RS2::FormatDXFRW));
    const LC_LineType* imported = graphic.findLineType(QStringLiteral("VENDOR_TAB"));
    REQUIRE(imported != nullptr);
    CHECK(imported->pattern == std::vector<double>{10.0, -5.0});

    QG_DlgOptionsDrawing dialog;
    dialog.setGraphic(&graphic);
    auto* tab = dialog.findChild<LC_LineTypesTab*>();
    REQUIRE(tab != nullptr);
    tab->loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {20.0, -10.0},
                                   QStringLiteral("Wider tab marks"))});
    pressOk(dialog);

    const QString secondPath = dir.filePath(QStringLiteral("second.dxf"));
    REQUIRE(filter.fileExport(graphic, secondPath, RS2::FormatDXFRW));
    RS_Graphic reloaded;
    reloaded.initForNewDocument();
    REQUIRE(filter.fileImport(reloaded, secondPath, RS2::FormatDXFRW));
    const LC_LineType* saved = reloaded.findLineType(QStringLiteral("VENDOR_TAB"));
    REQUIRE(saved != nullptr);
    CHECK(saved->pattern == std::vector<double>{20.0, -10.0});
    CHECK(saved->description == QStringLiteral("Wider tab marks"));
}


TEST_CASE("The tab enables edit only for a drawing's own entry",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
    addLineType(graphic, QStringLiteral("VENDOR_DOT"), {0.0, -5.0});
    addLineType(graphic, QStringLiteral("DASHED"), {25.0, -10.0});

    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    auto* editButton = tab.findChild<QToolButton*>(QStringLiteral("tbEdit"));
    REQUIRE(tree != nullptr);
    REQUIRE(editButton != nullptr);
    CHECK_FALSE(editButton->isEnabled());

    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    QTreeWidgetItem* builtInGroup = tree->topLevelItem(1);
    REQUIRE(drawingGroup != nullptr);
    REQUIRE(builtInGroup != nullptr);

    tree->setCurrentItem(drawingGroup);
    CHECK_FALSE(editButton->isEnabled());
    tree->setCurrentItem(builtInGroup);
    CHECK_FALSE(editButton->isEnabled());

    QTreeWidgetItem* continuous = childByText(builtInGroup, QStringLiteral("CONTINUOUS"));
    REQUIRE(continuous != nullptr);
    tree->setCurrentItem(continuous);
    CHECK_FALSE(editButton->isEnabled());

    QTreeWidgetItem* redefined = childByText(drawingGroup, QStringLiteral("DASHED"));
    REQUIRE(redefined != nullptr);
    tree->setCurrentItem(redefined);
    CHECK_FALSE(editButton->isEnabled());

    QTreeWidgetItem* custom = childByText(drawingGroup, QStringLiteral("VENDOR_TAB"));
    REQUIRE(custom != nullptr);
    tree->setCurrentItem(custom);
    CHECK(editButton->isEnabled());
}

TEST_CASE("The tab creates and edits line types through the editor",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                QStringLiteral("Tab marks"));

    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    auto* newButton = tab.findChild<QToolButton*>(QStringLiteral("tbNew"));
    auto* editButton = tab.findChild<QToolButton*>(QStringLiteral("tbEdit"));
    REQUIRE(tree != nullptr);
    REQUIRE(newButton != nullptr);
    REQUIRE(editButton != nullptr);

    bool answered = false;
    bool sawEditor = false;
    QTimer::singleShot(0, &tab, [&] {
        auto* editor = qobject_cast<LC_DlgLineTypeEditor*>(QApplication::activeModalWidget());
        if (editor == nullptr) {
            editor = tab.findChild<LC_DlgLineTypeEditor*>();
        }
        if (editor != nullptr) {
            sawEditor = true;
            editor->findChild<QLineEdit*>(QStringLiteral("leName"))
                ->setText(QStringLiteral("VENDOR_NEW"));
            editor->findChild<QLineEdit*>(QStringLiteral("leDescription"))
                ->setText(QStringLiteral("New vendor line"));
            editor->findChild<QLineEdit*>(QStringLiteral("lePattern"))
                ->setText(QStringLiteral("20, -10"));
            if (editor->isValid()) {
                editor->accept();
            } else {
                editor->reject();
            }
        }
        answered = true;
    });
    newButton->click();
    REQUIRE(answered);
    REQUIRE(sawEditor);

    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    REQUIRE(drawingGroup != nullptr);
    QTreeWidgetItem* created = childByText(drawingGroup, QStringLiteral("VENDOR_NEW"));
    REQUIRE(created != nullptr);
    CHECK(created->text(2) == QStringLiteral("New vendor line"));
    REQUIRE(tree->currentItem() != nullptr);
    CHECK(tree->currentItem()->text(0) == QStringLiteral("VENDOR_NEW"));

    QTreeWidgetItem* tabRow = childByText(drawingGroup, QStringLiteral("VENDOR_TAB"));
    REQUIRE(tabRow != nullptr);
    tree->setCurrentItem(tabRow);
    REQUIRE(editButton->isEnabled());

    answered = false;
    sawEditor = false;
    QTimer::singleShot(0, &tab, [&] {
        auto* editor = qobject_cast<LC_DlgLineTypeEditor*>(QApplication::activeModalWidget());
        if (editor == nullptr) {
            editor = tab.findChild<LC_DlgLineTypeEditor*>();
        }
        if (editor != nullptr) {
            sawEditor = true;
            editor->findChild<QLineEdit*>(QStringLiteral("leDescription"))
                ->setText(QStringLiteral("Wider tab marks"));
            editor->findChild<QLineEdit*>(QStringLiteral("lePattern"))
                ->setText(QStringLiteral("30, -15"));
            if (editor->isValid()) {
                editor->accept();
            } else {
                editor->reject();
            }
        }
        answered = true;
    });
    editButton->click();
    REQUIRE(answered);
    REQUIRE(sawEditor);

    tab.applyTo(graphic);
    const LC_LineType* edited = graphic.findLineType(QStringLiteral("VENDOR_TAB"));
    REQUIRE(edited != nullptr);
    CHECK(edited->pattern == std::vector<double>{30.0, -15.0});
    CHECK(edited->description == QStringLiteral("Wider tab marks"));
    CHECK(graphic.findLineType(QStringLiteral("VENDOR_NEW")) != nullptr);
}

TEST_CASE("The tab lists its drawing rows and enables export while any exist",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic emptyGraphic;
    emptyGraphic.initForNewDocument();
    LC_LineTypesTab emptyTab;
    emptyTab.setLineTypeList(&emptyGraphic.getLineTypeList(), RS2::Millimeter);
    auto* emptyExport = emptyTab.findChild<QToolButton*>(QStringLiteral("tbExport"));
    REQUIRE(emptyExport != nullptr);
    CHECK_FALSE(emptyExport->isEnabled());

    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                QStringLiteral("Tab marks"));
    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    auto* exportButton = tab.findChild<QToolButton*>(QStringLiteral("tbExport"));
    REQUIRE(exportButton != nullptr);
    CHECK(exportButton->isEnabled());

    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {20.0, -10.0},
                                  QStringLiteral("Wider tab marks")),
                     pendingEntry(QStringLiteral("VENDOR_NEW"), {30.0, -15.0},
                                  QStringLiteral("New vendor line"))});
    const std::vector<LC_LineType> rows = tab.drawingRows();
    REQUIRE(rows.size() == 2);
    CHECK(rows.at(0).name == QStringLiteral("VENDOR_NEW"));
    CHECK(rows.at(0).pattern == std::vector<double>{30.0, -15.0});
    CHECK(rows.at(1).name == QStringLiteral("VENDOR_TAB"));
    CHECK(rows.at(1).pattern == std::vector<double>{20.0, -10.0});
    CHECK(rows.at(1).description == QStringLiteral("Wider tab marks"));

    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(tree != nullptr);
    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    REQUIRE(drawingGroup != nullptr);
    REQUIRE(drawingGroup->childCount() == static_cast<int>(rows.size()));
    for (int i = 0; i < drawingGroup->childCount(); ++i) {
        CHECK(drawingGroup->child(i)->text(0) == rows.at(static_cast<std::size_t>(i)).name);
    }
}

TEST_CASE("writeLineTypeFile writes the entries and reports what it leaves out",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("vendor.lin"));
    const std::vector<LC_LineType> entries{
        pendingEntry(QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                     QStringLiteral("Tab marks")),
        pendingEntry(QStringLiteral("VENDOR_DASHDOT"), {20.0, -5.0, 0.0, -5.0}),
    };
    std::vector<LC_LinFile::Issue> issues;
    REQUIRE(LC_LineTypesTab::writeLineTypeFile(path, entries, &issues));
    CHECK(issues.empty());

    QFile file(path);
    REQUIRE(file.open(QFile::ReadOnly));
    const LC_LinFile::ReadResult result = LC_LinFile::read(file.readAll());
    file.close();
    REQUIRE(result.entries.size() == 2);
    CHECK(result.entries.at(0).name == QStringLiteral("VENDOR_TAB"));
    CHECK(result.entries.at(0).pattern == std::vector<double>{10.0, -5.0});
    CHECK(result.entries.at(0).description == QStringLiteral("Tab marks"));
    CHECK(result.entries.at(1).name == QStringLiteral("VENDOR_DASHDOT"));
    CHECK(result.entries.at(1).pattern == std::vector<double>{20.0, -5.0, 0.0, -5.0});

    const std::vector<LC_LineType> withBadName{
        pendingEntry(QStringLiteral("VENDOR_BAD") + QChar(0x01), {1.0, -1.0}),
    };
    std::vector<LC_LinFile::Issue> badIssues;
    const QString badPath = dir.filePath(QStringLiteral("bad.lin"));
    CHECK(LC_LineTypesTab::writeLineTypeFile(badPath, withBadName, &badIssues));
    REQUIRE(badIssues.size() == 1);
    CHECK(badIssues.front().name.startsWith(QStringLiteral("VENDOR_BAD")));
    QFile badFile(badPath);
    REQUIRE(badFile.open(QFile::ReadOnly));
    CHECK_FALSE(badFile.readAll().contains("VENDOR_BAD"));
    badFile.close();

    CHECK_FALSE(LC_LineTypesTab::writeLineTypeFile(
        dir.filePath(QStringLiteral("missing/vendor.lin")), entries, nullptr));
}

namespace {
void addUsedLineType(RS_Graphic& graphic, const QString& name) {
    RS_Pen pen(RS_Color(Qt::red), RS2::Width00, RS2::SolidLine);
    pen.setLineTypeName(name);
    auto* line = new RS_Line(&graphic, RS_LineData(RS_Vector{0.0, 0.0}, RS_Vector{1.0, 0.0}));
    line->setPen(pen);
    graphic.addEntity(line);
}

void saveAndReload(RS_Graphic& graphic, const QString& path, RS_Graphic& reloaded) {
    RS_FilterDXFRW filter;
    REQUIRE(filter.fileExport(graphic, path, RS2::FormatDXFRW));
    reloaded.initForNewDocument();
    REQUIRE(filter.fileImport(reloaded, path, RS2::FormatDXFRW));
}
} // namespace

TEST_CASE("Remove and Rename are enabled only for an unused drawing entry",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
    addLineType(graphic, QStringLiteral("VENDOR_DOT"), {0.0, -5.0});
    addLineType(graphic, QStringLiteral("DASHED"), {25.0, -10.0});
    addUsedLineType(graphic, QStringLiteral("VENDOR_DOT"));

    LC_LineTypesTab tab;
    tab.setUsedLineTypeNames(graphic.referencedLineTypeNames());
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    auto* removeButton = tab.findChild<QToolButton*>(QStringLiteral("tbRemove"));
    auto* renameButton = tab.findChild<QToolButton*>(QStringLiteral("tbRename"));
    REQUIRE(tree != nullptr);
    REQUIRE(removeButton != nullptr);
    REQUIRE(renameButton != nullptr);
    CHECK_FALSE(removeButton->isEnabled());
    CHECK_FALSE(renameButton->isEnabled());

    QTreeWidgetItem* drawingGroup = tree->topLevelItem(0);
    QTreeWidgetItem* builtInGroup = tree->topLevelItem(1);
    REQUIRE(drawingGroup != nullptr);
    REQUIRE(builtInGroup != nullptr);
    tree->setCurrentItem(drawingGroup);
    CHECK_FALSE(removeButton->isEnabled());
    tree->setCurrentItem(builtInGroup);
    CHECK_FALSE(removeButton->isEnabled());

    QTreeWidgetItem* continuous = childByText(builtInGroup, QStringLiteral("CONTINUOUS"));
    REQUIRE(continuous != nullptr);
    tree->setCurrentItem(continuous);
    CHECK_FALSE(removeButton->isEnabled());

    QTreeWidgetItem* redefined = childByText(drawingGroup, QStringLiteral("DASHED"));
    REQUIRE(redefined != nullptr);
    tree->setCurrentItem(redefined);
    CHECK_FALSE(removeButton->isEnabled());

    QTreeWidgetItem* used = childByText(drawingGroup, QStringLiteral("VENDOR_DOT"));
    REQUIRE(used != nullptr);
    tree->setCurrentItem(used);
    CHECK_FALSE(removeButton->isEnabled());
    CHECK_FALSE(renameButton->isEnabled());
    CHECK(used->toolTip(0) ==
          QStringLiteral("In use in the drawing, so it cannot be renamed or removed."));

    QTreeWidgetItem* unused = childByText(drawingGroup, QStringLiteral("VENDOR_TAB"));
    REQUIRE(unused != nullptr);
    tree->setCurrentItem(unused);
    CHECK(removeButton->isEnabled());
    CHECK(renameButton->isEnabled());

    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_NEW"), {20.0, -10.0})});
    drawingGroup = tree->topLevelItem(0);
    QTreeWidgetItem* created = childByText(drawingGroup, QStringLiteral("VENDOR_NEW"));
    REQUIRE(created != nullptr);
    tree->setCurrentItem(created);
    CHECK(removeButton->isEnabled());
    CHECK(renameButton->isEnabled());
}

TEST_CASE("Remove drops a pending entry or marks a table entry for removal",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    SECTION("a table entry disappears and stays out of a saved DXF") {
        RS_Graphic graphic;
        graphic.initForNewDocument();
        addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
        LC_LineTypesTab tab;
        tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
        CHECK(tab.removeLineType(QStringLiteral("VENDOR_TAB")));
        auto* tree = tab.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
        REQUIRE(tree != nullptr);
        CHECK(childByText(tree->topLevelItem(0), QStringLiteral("VENDOR_TAB")) == nullptr);
        tab.applyTo(graphic);
        CHECK(graphic.findLineType(QStringLiteral("VENDOR_TAB")) == nullptr);

        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        RS_Graphic reloaded;
        saveAndReload(graphic, dir.filePath(QStringLiteral("removed.dxf")), reloaded);
        CHECK(reloaded.findLineType(QStringLiteral("VENDOR_TAB")) == nullptr);
    }
    SECTION("a pending new entry is dropped") {
        RS_Graphic graphic;
        graphic.initForNewDocument();
        LC_LineTypesTab tab;
        tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
        tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_NEW"), {20.0, -10.0})});
        CHECK(tab.removeLineType(QStringLiteral("VENDOR_NEW")));
        CHECK_FALSE(tab.hasPendingEntries());
        tab.applyTo(graphic);
        CHECK(graphic.findLineType(QStringLiteral("VENDOR_NEW")) == nullptr);
    }
    SECTION("a removed name can be created again") {
        RS_Graphic graphic;
        graphic.initForNewDocument();
        addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
        LC_LineTypesTab tab;
        tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
        REQUIRE(tab.removeLineType(QStringLiteral("VENDOR_TAB")));
        tab.applyTo(graphic);
        tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {30.0, -15.0},
                                      QStringLiteral("Back again"))});
        tab.applyTo(graphic);
        const LC_LineType* added = graphic.findLineType(QStringLiteral("VENDOR_TAB"));
        REQUIRE(added != nullptr);
        CHECK(added->pattern == std::vector<double>{30.0, -15.0});
    }
}

TEST_CASE("Rename refuses bad, built-in, held, spelling-only and used names",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
    addLineType(graphic, QStringLiteral("VENDOR_DOT"), {0.0, -5.0});
    addLineType(graphic, QStringLiteral("VENDOR_USED"), {5.0, -5.0});
    addUsedLineType(graphic, QStringLiteral("VENDOR_USED"));
    LC_LineTypesTab tab;
    tab.setUsedLineTypeNames(graphic.referencedLineTypeNames());
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);

    QString error;
    CHECK_FALSE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QString(), &error));
    CHECK(error == QStringLiteral("Enter a name."));
    error.clear();
    CHECK_FALSE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("DASHED"), &error));
    CHECK(error == QStringLiteral("LibreCAD has a built-in line type of that name."));
    error.clear();
    CHECK_FALSE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("VENDOR_DOT"), &error));
    CHECK(error == QStringLiteral("The drawing already has a line type of that name."));
    error.clear();
    CHECK_FALSE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("vendor_tab"), &error));
    CHECK(error == QStringLiteral("The drawing already has a line type of that name."));
    error.clear();
    CHECK_FALSE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("BAD:NAME"), &error));
    CHECK(error == QStringLiteral("A name cannot hold any of these characters: <>/\\\":;?*|,=`"));
    CHECK_FALSE(tab.renameLineType(QStringLiteral("VENDOR_USED"), QStringLiteral("VENDOR_MOVED"), &error));
}

TEST_CASE("Rename moves a table entry and it survives a saved DXF",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0},
                QStringLiteral("Tab marks"));
    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    REQUIRE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("VENDOR_MOVED"),
                               nullptr));
    const std::vector<LC_LineType> rows = tab.drawingRows();
    REQUIRE(rows.size() == 1);
    CHECK(rows.front().name == QStringLiteral("VENDOR_MOVED"));
    tab.applyTo(graphic);
    const LC_LineType* moved = graphic.findLineType(QStringLiteral("VENDOR_MOVED"));
    REQUIRE(moved != nullptr);
    CHECK(moved->pattern == std::vector<double>{10.0, -5.0});
    CHECK(graphic.findLineType(QStringLiteral("VENDOR_TAB")) == nullptr);

    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    RS_Graphic reloaded;
    saveAndReload(graphic, dir.filePath(QStringLiteral("renamed.dxf")), reloaded);
    const LC_LineType* saved = reloaded.findLineType(QStringLiteral("VENDOR_MOVED"));
    REQUIRE(saved != nullptr);
    CHECK(saved->pattern == std::vector<double>{10.0, -5.0});
    CHECK(reloaded.findLineType(QStringLiteral("VENDOR_TAB")) == nullptr);
}

TEST_CASE("Rename works on a pending entry and through a chain",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_NEW"), {20.0, -10.0})});
    REQUIRE(tab.renameLineType(QStringLiteral("VENDOR_NEW"), QStringLiteral("VENDOR_MOVED"),
                               nullptr));
    tab.applyTo(graphic);
    CHECK(graphic.findLineType(QStringLiteral("VENDOR_NEW")) == nullptr);
    const LC_LineType* moved = graphic.findLineType(QStringLiteral("VENDOR_MOVED"));
    REQUIRE(moved != nullptr);
    CHECK(moved->pattern == std::vector<double>{20.0, -10.0});

    RS_Graphic chainGraphic;
    chainGraphic.initForNewDocument();
    addLineType(chainGraphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
    LC_LineTypesTab chain;
    chain.setLineTypeList(&chainGraphic.getLineTypeList(), RS2::Millimeter);
    REQUIRE(chain.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("VENDOR_B"),
                                 nullptr));
    REQUIRE(chain.renameLineType(QStringLiteral("VENDOR_B"), QStringLiteral("VENDOR_C"),
                                 nullptr));
    chain.applyTo(chainGraphic);
    CHECK(chainGraphic.findLineType(QStringLiteral("VENDOR_TAB")) == nullptr);
    CHECK(chainGraphic.findLineType(QStringLiteral("VENDOR_C")) != nullptr);
}

TEST_CASE("Edit and Rename keep the new name and the edited definition",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    SECTION("rename then edit") {
        RS_Graphic graphic;
        graphic.initForNewDocument();
        addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
        LC_LineTypesTab tab;
        tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
        REQUIRE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("VENDOR_B"),
                                   nullptr));
        tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_B"), {40.0, -20.0},
                                      QStringLiteral("Edited after rename"))});
        tab.applyTo(graphic);
        const LC_LineType* entry = graphic.findLineType(QStringLiteral("VENDOR_B"));
        REQUIRE(entry != nullptr);
        CHECK(entry->pattern == std::vector<double>{40.0, -20.0});
        CHECK(entry->description == QStringLiteral("Edited after rename"));
    }
    SECTION("edit then rename") {
        RS_Graphic graphic;
        graphic.initForNewDocument();
        addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
        LC_LineTypesTab tab;
        tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
        tab.loadEntries({pendingEntry(QStringLiteral("VENDOR_TAB"), {50.0, -25.0},
                                      QStringLiteral("Edited before rename"))});
        REQUIRE(tab.renameLineType(QStringLiteral("VENDOR_TAB"), QStringLiteral("VENDOR_C"),
                                   nullptr));
        tab.applyTo(graphic);
        CHECK(graphic.findLineType(QStringLiteral("VENDOR_TAB")) == nullptr);
        const LC_LineType* entry = graphic.findLineType(QStringLiteral("VENDOR_C"));
        REQUIRE(entry != nullptr);
        CHECK(entry->pattern == std::vector<double>{50.0, -25.0});
        CHECK(entry->description == QStringLiteral("Edited before rename"));
    }
}

TEST_CASE("The export and load views follow removals and renames",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_TAB"), {10.0, -5.0});
    addLineType(graphic, QStringLiteral("VENDOR_OLD"), {20.0, -10.0});
    LC_LineTypesTab tab;
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    REQUIRE(tab.removeLineType(QStringLiteral("VENDOR_TAB")));
    REQUIRE(tab.renameLineType(QStringLiteral("VENDOR_OLD"), QStringLiteral("VENDOR_NEW"),
                               nullptr));
    const std::vector<LC_LineType> rows = tab.drawingRows();
    REQUIRE(rows.size() == 1);
    CHECK(rows.front().name == QStringLiteral("VENDOR_NEW"));

    LC_DlgExportLineTypes exportDialog(nullptr, rows, RS2::Millimeter);
    auto* exportTree = exportDialog.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(exportTree != nullptr);
    REQUIRE(exportTree->topLevelItemCount() == 1);
    CHECK(exportTree->topLevelItem(0)->text(0) == QStringLiteral("VENDOR_NEW"));

    const QByteArray data("*VENDOR_TAB\nA,10,-5\n*VENDOR_OLD\nA,20,-10\n*VENDOR_NEW\nA,30,-15\n");
    LC_DlgLoadLineTypes loadDialog(nullptr, QStringLiteral("/tmp/vendor.lin"), data, nullptr,
                                   rows, RS2::Millimeter);
    auto* loadTree = loadDialog.findChild<QTreeWidget*>(QStringLiteral("twLineTypes"));
    REQUIRE(loadTree != nullptr);
    QTreeWidgetItem* newGroup = groupByText(loadTree, QStringLiteral("New"));
    QTreeWidgetItem* knownGroup = groupByText(loadTree, QStringLiteral("Already in this drawing"));
    REQUIRE(newGroup != nullptr);
    REQUIRE(knownGroup != nullptr);
    CHECK(childByText(newGroup, QStringLiteral("VENDOR_TAB")) != nullptr);
    CHECK(childByText(newGroup, QStringLiteral("VENDOR_OLD")) != nullptr);
    CHECK(childByText(knownGroup, QStringLiteral("VENDOR_NEW")) != nullptr);
    CHECK(childByText(knownGroup, QStringLiteral("VENDOR_OLD")) == nullptr);
}

TEST_CASE("Renames that hand a name on apply whatever their order", "[gui][linetype][dialog]") {
    (void)lc::test::application();
    RS_Graphic graphic;
    graphic.initForNewDocument();
    addLineType(graphic, QStringLiteral("VENDOR_A"), {10.0, -5.0}, QStringLiteral("First"));
    addLineType(graphic, QStringLiteral("VENDOR_B"), {20.0, -10.0}, QStringLiteral("Second"));

    LC_LineTypesTab tab;
    tab.setUsedLineTypeNames({});
    tab.setLineTypeList(&graphic.getLineTypeList(), RS2::Millimeter);
    QString error;
    REQUIRE(tab.renameLineType(QStringLiteral("VENDOR_B"), QStringLiteral("VENDOR_C"), &error));
    REQUIRE(tab.renameLineType(QStringLiteral("VENDOR_A"), QStringLiteral("VENDOR_B"), &error));
    tab.applyTo(graphic);

    const LC_LineType* b = graphic.findLineType(QStringLiteral("VENDOR_B"));
    const LC_LineType* c = graphic.findLineType(QStringLiteral("VENDOR_C"));
    REQUIRE(b != nullptr);
    REQUIRE(c != nullptr);
    CHECK(b->description == QStringLiteral("First"));
    CHECK(c->description == QStringLiteral("Second"));
    CHECK(graphic.findLineType(QStringLiteral("VENDOR_A")) == nullptr);
}


TEST_CASE("The action's tab index names the Line Types page",
          "[gui][linetype][dialog]") {
    (void)lc::test::application();
    QG_DlgOptionsDrawing dialog;
    auto* tabs = dialog.findChild<QTabWidget*>(QStringLiteral("tabWidget"));
    REQUIRE(tabs != nullptr);
    auto* page = qobject_cast<LC_LineTypesTab*>(
        tabs->widget(QG_DlgOptionsDrawing::kLineTypesTabIndex));
    REQUIRE(page != nullptr);
    CHECK(page == dialog.findChild<LC_LineTypesTab*>());
    CHECK(tabs->currentIndex() != QG_DlgOptionsDrawing::kLineTypesTabIndex);

    dialog.showInitialTab(QG_DlgOptionsDrawing::kLineTypesTabIndex);
    CHECK(tabs->currentIndex() == QG_DlgOptionsDrawing::kLineTypesTabIndex);
}
