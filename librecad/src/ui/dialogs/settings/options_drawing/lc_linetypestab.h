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

#ifndef LC_LINETYPESTAB_H
#define LC_LINETYPESTAB_H

#include <QHash>
#include <QSet>
#include <QHash>
#include <QSet>
#include <QSize>
#include <QString>
#include <QWidget>

#include <vector>

#include "lc_linfile.h"
#include "rs.h"

class LC_LineTypeList;
class QTreeWidgetItem;
class RS_Graphic;

namespace Ui {
    class LC_LineTypesTab;
}

/// The Line Types tab of Drawing Preferences: a drawing's line types, the ones
/// it defines first, each with a picture of its dashes.
class LC_LineTypesTab : public QWidget {
    Q_OBJECT
public:
    explicit LC_LineTypesTab(QWidget* parent = nullptr);
    ~LC_LineTypesTab() override;
    void setLineTypeList(const LC_LineTypeList* list, RS2::Unit unit);
    /// Names the drawing uses; their rows cannot be renamed or removed.
    void setUsedLineTypeNames(const std::vector<QString>& names);
    /// The icon size shared with the load chooser.
    static QSize entryIconSize();
    /// The pixels per drawing unit of the full-size sample.
    static double samplePixelsPerUnit(RS2::Unit unit);
    /// Reads a line type file; false when the file cannot be opened.
    static bool readLineTypeFile(const QString& path, QByteArray& data);
    /// The sentence that says why a line type file issue refused a record.
    static QString issueReason(LC_LinFile::Issue::Kind kind);
    /// Writes the entries to a line type file; false when it cannot be written.
    static bool writeLineTypeFile(const QString& path,
                                  const std::vector<LC_LineType>& entries,
                                  std::vector<LC_LinFile::Issue>* issues);
    /// The line types shown under "This drawing", pending definitions applied.
    std::vector<LC_LineType> drawingRows() const;
    /// Adds new entries and replaces existing definitions; the latest wins.
    void loadEntries(const std::vector<LC_LineType>& entries);
    bool hasPendingEntries() const;
    /// Drops a pending new entry or marks a table entry for removal.
    bool removeLineType(const QString& name);
    /// Renames a pending new entry or marks a table entry for renaming.
    bool renameLineType(const QString& oldName, const QString& newName, QString* error);
    /// Adds, redefines, renames and removes the pending changes in the drawing.
    void applyTo(RS_Graphic& graphic) const;
signals:
    void lineTypesChanged();
private:
    void loadFromFile();
    void exportLineTypes();
    void updateExportEnabled() const;
    void updateRowActions() const;
    void removeCurrentLineType();
    void renameCurrentLineType();
    void newLineType();
    void editCurrentLineType();
    void updateEditEnabled() const;
    bool isEditableItem(const QTreeWidgetItem* item) const;
    bool isUnusedDrawingItem(const QTreeWidgetItem* item) const;
    QString tableKeyForDisplayed(const QString& name) const;
    void refillTree();
    int pendingIndex(const QString& name) const;
    QString nameError(const QString& name, const QString& oldKey) const;
    Ui::LC_LineTypesTab* ui;
    const LC_LineTypeList* m_list{nullptr};
    RS2::Unit m_unit{RS2::None};
    QSet<QString> m_usedKeys;
    QSet<QString> m_pendingRemovals;
    QHash<QString, QString> m_pendingRenames;
    QSet<QString> m_pendingNewKeys;
    std::vector<LC_LineType> m_pendingEntries;
};

#endif
