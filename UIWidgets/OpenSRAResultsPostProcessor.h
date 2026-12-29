#ifndef OpenSRAResultsPostProcessor_H
#define OpenSRAResultsPostProcessor_H
/* *****************************************************************************
Copyright (c) 2016-2021, The Regents of the University of California (Regents).
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

The views and conclusions contained in the software and documentation are those
of the authors and should not be interpreted as representing official policies,
either expressed or implied, of the FreeBSD Project.

REGENTS SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE.
THE SOFTWARE AND ACCOMPANYING DOCUMENTATION, IF ANY, PROVIDED HEREUNDER IS
PROVIDED "AS IS". REGENTS HAS NO OBLIGATION TO PROVIDE MAINTENANCE, SUPPORT,
UPDATES, ENHANCEMENTS, OR MODIFICATIONS.

*************************************************************************** */

// Written by: Stevan Gavrilovic

#include "SimCenterAppWidget.h"

class QGISVisualizationWidget;
class QgsMapLayer;
class QgsVectorLayer;
class SimCenterMapcanvasWidget;
class QComboBox;
class QSplitter;
class QTableWidget;
#ifdef OpenSRA
class TreeItem;
class MutuallyExclusiveListWidget;
#endif

class OpenSRAResultsPostProcessor : public SimCenterAppWidget
{
    Q_OBJECT

public:

    OpenSRAResultsPostProcessor(QWidget *parent, QGISVisualizationWidget* visWidget);

    int importResults(const QString& pathToResults);

    void clear(void);

private slots:

#ifdef OpenSRA
    void handleListSelection(const TreeItem* itemSelected);
#else
    void handleResultSelection(int index);
#endif

    void handleModifyLegend(void);

private:

    int importResultVisuals(const QString& pathToResults);

    int getSetupConfigParams(const QString& pathToResults);

    void applyResultField(const QString& fieldName);

#ifndef OpenSRA
    void populateResultsTable(QgsVectorLayer* layer, const QStringList& resultFields);
#endif

    QgsVectorLayer* findMeanResultsLayer(void) const;

    void applyCaseFieldVisibility(QgsVectorLayer* layer, const QString& selectedField);

    void clearIdentifyResults(void);

    QGISVisualizationWidget* theVisualizationWidget;

#ifdef OpenSRA
    MutuallyExclusiveListWidget* listWidget = nullptr;
#else
    QSplitter* resultsSplitter = nullptr;
    SimCenterMapcanvasWidget* mapViewWidget = nullptr;
    QComboBox* resultFieldComboBox = nullptr;
    QTableWidget* resultsTableWidget = nullptr;
#endif

    QList<QgsMapLayer*> results_layers;

    QString IMSourceType;
    QString infraType;
    QString initIMSourceType;
    QString initInfraType;
};

#endif // OpenSRAResultsPostProcessor_H
