/*
 * ********************************************************************************
 * This file is part of the LibreCAD project, a 2D CAD program
 *
 * Copyright (C) 2026 LibreCAD.org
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
 * ********************************************************************************
 */

#include "lc_linetypestab.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include <QDir>
#include <QFile>
#include <QFont>
#include <QStringList>
#include <QHeaderView>
#include <QMessageBox>
#include <QPalette>
#include <QSize>
#include <QToolButton>
#include <QTreeWidgetItem>

#include "lc_dlgexportlinetypes.h"
#include "lc_dlglinetypeeditor.h"
#include "lc_dlgloadlinetypes.h"
#include "lc_filenameselectionservice.h"
#include "lc_linetype.h"
#include "lc_linetypelist.h"
#include "lc_linetypenames.h"
#include "qg_linetypebox.h"
#include "rs.h"
#include "rs_graphic.h"
#include "rs_settings.h"
#include "rs_units.h"
#include "ui_lc_linetypestab.h"

namespace {
// About a pixel per millimeter of the sample length below.
const QSize kEntryIconSize(96, 14);
// The Appearance column shows about this much of a line at full size, as other
// CAD programs show a sample, so line types that differ only in size look
// different.
const double kSampleLengthMm = 100.0;

QTreeWidgetItem* addGroupRow(QTreeWidget* tree, const QString& title) {
    auto* item = new QTreeWidgetItem(tree);
    item->setText(0, title);
    item->setFlags(Qt::ItemIsEnabled);
    item->setFirstColumnSpanned(true);
    QFont font = item->font(0);
    font.setBold(true);
    item->setFont(0, font);
    return item;
}

QTreeWidgetItem* addEntryRow(QTreeWidgetItem* parent, const LC_LineType& entry,
                             const double pixelsPerUnit, const QSize& iconSize,
                             const qreal devicePixelRatio, const QPalette& palette) {
    auto* item = new QTreeWidgetItem(parent);
    item->setText(0, entry.name);
    item->setIcon(1, QG_LineTypeBox::patternIcon(entry.pattern, pixelsPerUnit, iconSize,
                                                 devicePixelRatio, palette));
    item->setText(2, entry.description);
    // The stored name maps a row back to its table entry.
    item->setData(0, Qt::UserRole, entry.name);
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return item;
}
}

void LC_LineTypesTab::setUsedLineTypeNames(const std::vector<QString>& names) {
    (void) names;
}

bool LC_LineTypesTab::removeLineType(const QString& name) {
    (void) name;
    return false;
}

bool LC_LineTypesTab::renameLineType(const QString& oldName, const QString& newName,
                                     QString* error) {
    (void) oldName;
    (void) newName;
    if (error != nullptr) {
        error->clear();
    }
    return false;
}

LC_LineTypesTab::LC_LineTypesTab(QWidget* parent)
    : QWidget(parent), ui(new Ui::LC_LineTypesTab) {
    ui->setupUi(this);
    ui->tbRemove->setEnabled(false);
    ui->tbRename->setEnabled(false);
    ui->twLineTypes->setIconSize(kEntryIconSize);
    ui->twLineTypes->header()->setStretchLastSection(true);
    const bool autoRaise = LC_GET_ONE_BOOL("Widgets", "DockWidgetsFlatIcons", true);
    ui->tbNew->setAutoRaise(autoRaise);
    ui->tbEdit->setAutoRaise(autoRaise);
    ui->tbExport->setAutoRaise(autoRaise);
    ui->tbLoad->setAutoRaise(autoRaise);
    connect(ui->tbNew, &QToolButton::clicked, this, &LC_LineTypesTab::newLineType);
    connect(ui->tbEdit, &QToolButton::clicked, this, &LC_LineTypesTab::editCurrentLineType);
    connect(ui->tbExport, &QToolButton::clicked, this, &LC_LineTypesTab::exportLineTypes);
    connect(ui->tbLoad, &QToolButton::clicked, this, &LC_LineTypesTab::loadFromFile);
    connect(ui->twLineTypes, &QTreeWidget::currentItemChanged, this,
            &LC_LineTypesTab::updateEditEnabled);
    connect(ui->twLineTypes, &QTreeWidget::itemDoubleClicked, this,
            &LC_LineTypesTab::editCurrentLineType);
    updateEditEnabled();
}

LC_LineTypesTab::~LC_LineTypesTab() {
    delete ui;
}

QSize LC_LineTypesTab::entryIconSize() {
    return kEntryIconSize;
}

double LC_LineTypesTab::samplePixelsPerUnit(const RS2::Unit unit) {
    const RS2::Unit sampleUnit = unit == RS2::None ? RS2::Millimeter : unit;
    double sampleLength = RS_Units::convert(kSampleLengthMm, RS2::Millimeter, sampleUnit);
    if (!std::isfinite(sampleLength) || !(sampleLength > 0.0)) {
        sampleLength = kSampleLengthMm;
    }
    return entryIconSize().width() / sampleLength;
}

QString LC_LineTypesTab::issueReason(const LC_LinFile::Issue::Kind kind) {
    switch (kind) {
        case LC_LinFile::Issue::Kind::UnknownLine:
            return tr("is not part of a line type");
        case LC_LinFile::Issue::Kind::MissingPattern:
            return tr("has no line of dashes");
        case LC_LinFile::Issue::Kind::OrphanPattern:
            return tr("is a line of dashes without a name");
        case LC_LinFile::Issue::Kind::BadNumber:
            return tr("holds a value that is not a number");
        case LC_LinFile::Issue::Kind::FirstElementNotDash:
            return tr("starts with a gap");
        case LC_LinFile::Issue::Kind::CannotDraw:
            return tr("draws nothing");
        case LC_LinFile::Issue::Kind::TooManyElements:
            return tr("has more dashes and gaps than LibreCAD draws");
        case LC_LinFile::Issue::Kind::ComplexElement:
            return tr("holds text or shapes, which LibreCAD cannot draw");
        case LC_LinFile::Issue::Kind::InvalidName:
            return tr("is not a name a line type can have");
        case LC_LinFile::Issue::Kind::BuiltInName:
            return tr("is the name of a line type LibreCAD has built in");
        case LC_LinFile::Issue::Kind::DuplicateName:
            return tr("repeats a name the file already has");
    }
    return QString();
}

void LC_LineTypesTab::setLineTypeList(const LC_LineTypeList* list, const RS2::Unit unit) {
    m_list = list;
    m_unit = unit;
    refillTree();
}

int LC_LineTypesTab::pendingIndex(const QString& name) const {
    const QString key = LC_LineTypeNames::foldName(name.trimmed());
    for (std::size_t i = 0; i < m_pendingEntries.size(); ++i) {
        if (m_pendingEntries[i].key() == key) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<LC_LineType> LC_LineTypesTab::drawingRows() const {
    std::vector<LC_LineType> rows;
    if (m_list == nullptr) {
        return rows;
    }
    std::vector<const LC_LineType*> entries;
    for (unsigned i = 0; i < m_list->count(); ++i) {
        const LC_LineType* entry = m_list->at(i);
        if (entry != nullptr && QG_LineTypeBox::isDrawingEntry(*entry)) {
            entries.push_back(entry);
        }
    }
    for (const LC_LineType& entry : m_pendingEntries) {
        auto existing = std::find_if(entries.begin(), entries.end(),
                                     [&entry](const LC_LineType* row) {
                                         return row->key() == entry.key();
                                     });
        if (existing != entries.end()) {
            *existing = &entry;
        } else {
            entries.push_back(&entry);
        }
    }
    // The combo lists the drawing's own line types in this order too.
    std::sort(entries.begin(), entries.end(),
              [](const LC_LineType* left, const LC_LineType* right) {
                  return left->key() < right->key();
              });
    rows.reserve(entries.size());
    for (const LC_LineType* entry : entries) {
        rows.push_back(*entry);
    }
    return rows;
}

void LC_LineTypesTab::refillTree() {
    ui->twLineTypes->clear();
    if (m_list == nullptr) {
        return;
    }

    QTreeWidgetItem* drawingGroup = addGroupRow(ui->twLineTypes, tr("This drawing"));
    QTreeWidgetItem* builtInGroup = addGroupRow(ui->twLineTypes, tr("Built-in"));

    std::vector<const LC_LineType*> builtInEntries;
    for (unsigned i = 0; i < m_list->count(); ++i) {
        const LC_LineType* entry = m_list->at(i);
        if (entry == nullptr) {
            continue;
        }
        if (QG_LineTypeBox::isDrawingEntry(*entry)) {
            continue;
        }
        const RS2::LineType type = LC_LineTypeNames::nameToLineType(entry->name);
        if (type != RS2::LineByLayer && type != RS2::LineByBlock) {
            builtInEntries.push_back(entry);
        }
    }

    const QSize iconSize = ui->twLineTypes->iconSize();
    const double pixelsPerUnit = samplePixelsPerUnit(m_unit);
    const qreal devicePixelRatio = devicePixelRatioF();
    const QPalette& currentPalette = palette();
    for (const LC_LineType& entry : drawingRows()) {
        addEntryRow(drawingGroup, entry, pixelsPerUnit, iconSize, devicePixelRatio, currentPalette);
    }
    for (const LC_LineType* entry : builtInEntries) {
        addEntryRow(builtInGroup, *entry, pixelsPerUnit, iconSize, devicePixelRatio, currentPalette);
    }

    ui->twLineTypes->expandAll();
    ui->twLineTypes->resizeColumnToContents(0);
    ui->twLineTypes->resizeColumnToContents(1);
    updateEditEnabled();
    updateExportEnabled();
}

bool LC_LineTypesTab::isEditableItem(const QTreeWidgetItem* item) const {
    if (item == nullptr || item->parent() != ui->twLineTypes->topLevelItem(0)) {
        return false;
    }
    const QString name = item->data(0, Qt::UserRole).toString();
    return !name.isEmpty() && !LC_LineTypeList::isBuiltInName(name);
}

void LC_LineTypesTab::updateEditEnabled() const {
    ui->tbEdit->setEnabled(isEditableItem(ui->twLineTypes->currentItem()));
}

void LC_LineTypesTab::updateExportEnabled() const {
    const QTreeWidgetItem* drawingGroup = ui->twLineTypes->topLevelItem(0);
    ui->tbExport->setEnabled(drawingGroup != nullptr && drawingGroup->childCount() > 0);
}

void LC_LineTypesTab::newLineType() {
    LC_DlgLineTypeEditor editor(this, m_list, m_pendingEntries, m_unit);
    if (editor.exec() == QDialog::Accepted) {
        loadEntries({editor.result()});
    }
}

void LC_LineTypesTab::editCurrentLineType() {
    const QTreeWidgetItem* item = ui->twLineTypes->currentItem();
    if (!isEditableItem(item)) {
        return;
    }
    const QString name = item->data(0, Qt::UserRole).toString();
    const int index = pendingIndex(name);
    const LC_LineType* entry = index >= 0 ? &m_pendingEntries[static_cast<std::size_t>(index)]
                                           : (m_list != nullptr ? m_list->find(name) : nullptr);
    if (entry == nullptr) {
        return;
    }
    LC_DlgLineTypeEditor editor(this, m_list, m_pendingEntries, m_unit, entry);
    if (editor.exec() == QDialog::Accepted) {
        loadEntries({editor.result()});
    }
}

void LC_LineTypesTab::loadEntries(const std::vector<LC_LineType>& entries) {
    QString firstLoadedKey;
    for (const LC_LineType& entry : entries) {
        const int index = pendingIndex(entry.name);
        if (index >= 0) {
            // A later load of the same name replaces the pending one.
            m_pendingEntries[static_cast<std::size_t>(index)] = entry;
        } else {
            m_pendingEntries.push_back(entry);
        }
        if (firstLoadedKey.isEmpty()) {
            firstLoadedKey = entry.key();
        }
    }
    if (firstLoadedKey.isEmpty()) {
        return;
    }
    refillTree();
    QTreeWidgetItem* drawingGroup = ui->twLineTypes->topLevelItem(0);
    if (drawingGroup != nullptr) {
        for (int i = 0; i < drawingGroup->childCount(); ++i) {
            QTreeWidgetItem* item = drawingGroup->child(i);
            const QString name = item->data(0, Qt::UserRole).toString();
            if (LC_LineTypeNames::foldName(name.trimmed()) == firstLoadedKey) {
                ui->twLineTypes->setCurrentItem(item);
                ui->twLineTypes->scrollToItem(item);
                break;
            }
        }
    }
    emit lineTypesChanged();
}

bool LC_LineTypesTab::hasPendingEntries() const {
    return !m_pendingEntries.empty();
}

void LC_LineTypesTab::applyTo(RS_Graphic& graphic) const {
    for (const LC_LineType& entry : m_pendingEntries) {
        if (graphic.findLineType(entry.name) != nullptr) {
            // The writer saves the table's definition over the record the
            // drawing's file had, so the new definition survives a save.
            graphic.redefineLineType(entry.name, entry.pattern, entry.description);
        } else {
            graphic.addLineType(new LC_LineType(entry));
        }
    }
}

bool LC_LineTypesTab::writeLineTypeFile(const QString& path,
                                        const std::vector<LC_LineType>& entries,
                                        std::vector<LC_LinFile::Issue>* issues) {
    // The file carries the drawing's values in its own unit; the reader asks
    // the unit when the file is loaded again.
    const QByteArray data = LC_LinFile::write(entries, issues);
    QFile file(path);
    if (!file.open(QFile::WriteOnly | QFile::Truncate)) {
        return false;
    }
    return file.write(data) == data.size();
}

void LC_LineTypesTab::exportLineTypes() {
    const std::vector<LC_LineType> rows = drawingRows();
    LC_DlgExportLineTypes dialog(this, rows, m_unit);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const std::vector<LC_LineType> chosen = dialog.chosenEntries();
    QString fileName;
    if (!LC_FileNameSelectionService::doObtainFileName(
            this, fileName, false, "lin", QStringLiteral("line_types"),
            tr("Export Line Types"), tr("Export Line Types"), tr("Line type file (*.%1)"))) {
        return;
    }
    std::vector<LC_LinFile::Issue> issues;
    if (!writeLineTypeFile(fileName, chosen, &issues)) {
        QMessageBox::critical(this, tr("Export Line Types"),
                              tr("Cannot write %1.").arg(QDir::toNativeSeparators(fileName)));
        return;
    }
    const int written = static_cast<int>(chosen.size()) - static_cast<int>(issues.size());
    QString message = tr("Line types exported: %1.").arg(written);
    if (!issues.empty()) {
        QStringList lines;
        const int shown = std::min(20, static_cast<int>(issues.size()));
        for (int i = 0; i < shown; ++i) {
            const LC_LinFile::Issue& issue = issues[static_cast<std::size_t>(i)];
            lines << issue.name + QStringLiteral(": ") + issueReason(issue.kind);
        }
        if (static_cast<int>(issues.size()) > shown) {
            lines << QStringLiteral("...");
        }
        message += QStringLiteral("\n\n") + tr("Left out:") + QStringLiteral("\n") +
                   lines.join(QStringLiteral("\n"));
    }
    QMessageBox::information(this, tr("Export Line Types"), message);
}

bool LC_LineTypesTab::readLineTypeFile(const QString& path, QByteArray& data) {
    QFile file(path);
    if (!file.open(QFile::ReadOnly)) {
        return false;
    }
    data = file.readAll();
    return true;
}

void LC_LineTypesTab::loadFromFile() {
    QString fileName;
    if (!LC_FileNameSelectionService::doObtainFileName(
            this, fileName, true, "lin", QStringLiteral("line_types"), tr("Load Line Types"),
            tr("Load Line Types"), tr("Line type file (*.%1)"))) {
        return;
    }
    QByteArray data;
    if (!readLineTypeFile(fileName, data)) {
        QMessageBox::critical(this, tr("Load Line Types"),
                              tr("Cannot open %1.").arg(QDir::toNativeSeparators(fileName)));
        return;
    }
    const LC_LinFile::ReadResult probe = LC_LinFile::read(data);
    if (probe.entries.empty() && probe.issues.empty()) {
        QMessageBox::information(this, tr("Load Line Types"), tr("The file holds no line types."));
        return;
    }
    LC_DlgLoadLineTypes dialog(this, fileName, data, m_list, m_pendingEntries, m_unit);
    if (dialog.exec() == QDialog::Accepted) {
        loadEntries(dialog.chosenEntries());
    }
}
