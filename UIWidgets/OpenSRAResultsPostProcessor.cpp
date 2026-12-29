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

#include "OpenSRAResultsPostProcessor.h"
#include "QGISVisualizationWidget.h"
#include "SimCenterMapcanvasWidget.h"

#include <qgisapp.h>
#include <qgsmaptoolidentifyaction.h>
#ifdef OpenSRA
#include "TreeItem.h"
#include "MutuallyExclusiveListWidget.h"
#endif

#include <QAbstractItemView>
#include <QComboBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>


// GIS headers
#include <qgslayertree.h>
#include <qgslinesymbol.h>
#include <qgsmapcanvas.h>
#include <qgseditorwidgetsetup.h>
#include <qgsrenderer.h>
#include <qgsgraduatedsymbolrenderer.h>
#include <qgslayertreeview.h>
#include <qgsdataprovider.h>
#include <qgsvectorlayer.h>
#include <qgsfields.h>
#include <qgsfeature.h>
#include <qgsfeatureiterator.h>
#include <qgscoordinatetransform.h>
#include <qgsproject.h>


#ifdef OpenSRA
namespace
{
QString sourceLayerName(const QgsMapLayer* layer)
{
    if (layer == nullptr)
        return QString();

    const QStringList sourceParts = layer->source().split('|');
    for (const QString& part : sourceParts)
    {
        if (part.startsWith("layername=", Qt::CaseInsensitive))
            return part.mid(QString("layername=").size());
    }

    return QString();
}


QString resultLayerDisplayName(const QString& sourceName)
{
    if (sourceName.compare("locations_with_crossings", Qt::CaseInsensitive) == 0)
        return "Locations with Crossings";
    if (sourceName.compare("mean_annual_rate_of_failure", Qt::CaseInsensitive) == 0)
        return "Mean Annual Rate of Failure";
    if (sourceName.compare("qfault_crossed_primary", Qt::CaseInsensitive) == 0)
        return "Primary Fault Crossings";
    if (sourceName.compare("qfault_crossed_secondary", Qt::CaseInsensitive) == 0)
        return "Secondary Fault Crossings";
    if (sourceName.compare("section_traces", Qt::CaseInsensitive) == 0)
        return "Section Traces";
    if (sourceName.compare("deformation_polygons_crossed", Qt::CaseInsensitive) == 0)
        return "Deformation Polygons Crossed";
    if (sourceName.compare("caprocks_with_crossings", Qt::CaseInsensitive) == 0)
        return "Caprocks with Crossings";

    QString displayName = sourceName;
    displayName.replace('_', ' ');
    if (!displayName.isEmpty())
        displayName[0] = displayName.at(0).toUpper();
    return displayName;
}
}
#endif


OpenSRAResultsPostProcessor::OpenSRAResultsPostProcessor(QWidget *parent, QGISVisualizationWidget* visWidget) : SimCenterAppWidget(parent), theVisualizationWidget(visWidget)
{
    // initialize IM Source type for graduated renderer bin limits
    this->IMSourceType = "Not ShakeMap";
    this->infraType = "below_ground";
    this->initIMSourceType = "Not ShakeMap";
    this->initInfraType = "below_ground";

    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);

#ifdef OpenSRA
    const char* resultHeaderString =
        "Results:\n"
        "- Mean annual rate of occurrence\n"
        "  of the loss metric (number of\n"
        "  occurrences per year across all events)\n";
    listWidget = new MutuallyExclusiveListWidget(this, resultHeaderString);
    listWidget->setWordWrap(true);
    listWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    listWidget->setMinimumWidth(1);
    listWidget->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    // Fit the result text to the panel width. ResizeToContents used the full
    // unwrapped header text as a minimum and forced the panel off-screen.
    listWidget->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    listWidget->hide();
    mainLayout->addWidget(listWidget);

    connect(listWidget, &MutuallyExclusiveListWidget::itemChecked,
            this, &OpenSRAResultsPostProcessor::handleListSelection);
#else
    // A direct splitter is used instead of nesting a QMainWindow inside the
    // persistent QTabWidget page.  Nested dock windows can remain unpainted
    // when this page is removed and reinserted during repeated imports.
    resultsSplitter = new QSplitter(Qt::Horizontal, this);
    resultsSplitter->setChildrenCollapsible(false);
    // This persistent page is constructed before it is added as a results tab.
    // Keep its child hierarchy hidden until OpenSRA results are imported.
    resultsSplitter->hide();
    mainLayout->addWidget(resultsSplitter);

    auto* mapPanel = new QGroupBox("Regional Map", resultsSplitter);
    auto* mapPanelLayout = new QVBoxLayout(mapPanel);
    mapPanelLayout->setContentsMargins(4, 8, 4, 4);
    mapViewWidget = theVisualizationWidget->getMapViewWidget("OpenSRAResultsWidget");
    mapViewWidget->enablePanTool();
    mapPanelLayout->addWidget(mapViewWidget);
    resultsSplitter->addWidget(mapPanel);

    auto* resultsPanel = new QGroupBox("Gas Pipeline Results", resultsSplitter);
    auto* resultsPanelLayout = new QVBoxLayout(resultsPanel);

    auto* descriptionLabel = new QLabel(
        "Mean annual rate of occurrence (number of occurrences per year across all events).",
        resultsPanel);
    descriptionLabel->setWordWrap(true);
    resultsPanelLayout->addWidget(descriptionLabel);

    auto* selectorLayout = new QHBoxLayout();
    selectorLayout->addWidget(new QLabel("Map Result:", resultsPanel));
    resultFieldComboBox = new QComboBox(resultsPanel);
    resultFieldComboBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    selectorLayout->addWidget(resultFieldComboBox);
    resultsPanelLayout->addLayout(selectorLayout);

    resultsTableWidget = new QTableWidget(resultsPanel);
    resultsTableWidget->setAlternatingRowColors(true);
    resultsTableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);
    resultsTableWidget->setSelectionBehavior(QAbstractItemView::SelectRows);
    resultsTableWidget->setSelectionMode(QAbstractItemView::SingleSelection);
    resultsTableWidget->verticalHeader()->setVisible(false);
    resultsTableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    resultsPanelLayout->addWidget(resultsTableWidget);

    resultsPanel->setMinimumWidth(475);
    resultsSplitter->addWidget(resultsPanel);
    resultsSplitter->setStretchFactor(0, 7);
    resultsSplitter->setStretchFactor(1, 3);
    resultsSplitter->setSizes({700, 400});

    connect(resultFieldComboBox, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &OpenSRAResultsPostProcessor::handleResultSelection);
#endif

}


void OpenSRAResultsPostProcessor::handleModifyLegend(void)
{
    auto res_layer = findMeanResultsLayer();
    if (res_layer == nullptr)
        return;

    auto layerId = res_layer->id();

    theVisualizationWidget->handleLegendChange(layerId);
}


int OpenSRAResultsPostProcessor::importResultVisuals(const QString& pathToResults)
{
    QFileInfo resultsDir(pathToResults);

    if (!resultsDir.exists())
        throw QString("Error, could not find the results file 'analysis_summary.gpkg' in the folder: "+pathToResults);

#ifdef OpenSRA
    // OpenSRA's Visualization panel exposes all supporting GeoPackage layers.
    // Preserve that full view, but replace the former repeated "Results" label
    // with a descriptive name derived from each source table.
    results_layers = theVisualizationWidget->addVectorInGroup(pathToResults, "Results", "ogr");
    for (auto* layer : results_layers)
    {
        const QString sourceName = sourceLayerName(layer);
        if (!sourceName.isEmpty())
            layer->setName(resultLayerDisplayName(sourceName));
    }

    // Stack the result layers so the fault-crossing zones cannot cover the
    // pipeline linework: pipelines (mean results) on top, then crossing
    // locations, then section traces, with the primary fault crossings at
    // the very back. Unlisted tables land between caprocks and traces.
    auto rankOf = [](const QgsMapLayer* layer) -> int {
        static const QStringList topToBottom = {
            QStringLiteral("mean_annual_rate_of_failure"),
            QStringLiteral("locations_with_crossings"),
            QStringLiteral("deformation_polygons_crossed"),
            QStringLiteral("caprocks_with_crossings"),
            QStringLiteral("section_traces"),
            QStringLiteral("qfault_crossed_secondary"),
            QStringLiteral("qfault_crossed_primary"),
        };
        const int idx = topToBottom.indexOf(sourceLayerName(layer).toLower());
        return idx < 0 ? 35 : idx * 10;
    };
    QList<QgsMapLayer*> orderedLayers = results_layers;
    std::stable_sort(orderedLayers.begin(), orderedLayers.end(),
                     [&rankOf](QgsMapLayer* a, QgsMapLayer* b) { return rankOf(a) < rankOf(b); });

    // Reinsert the result nodes at the top of the layer tree in that order;
    // rendering follows the tree order, so lower nodes draw behind.
    auto* layerTreeRoot = QgsProject::instance()->layerTreeRoot();
    int insertPos = 0;
    for (auto* layer : orderedLayers)
    {
        QgsLayerTreeLayer* node = layerTreeRoot->findLayer(layer->id());
        if (node == nullptr)
            continue;
        auto* nodeClone = node->clone();
        layerTreeRoot->insertChildNode(insertPos++, nodeClone);
        // addMapLayer() places new nodes at the legend's current insertion
        // point, which follows the layer-tree selection — often inside an
        // asset group such as "Pipeline Network". removeChildNode() on the
        // root is a silent no-op for a node nested in a group, which left
        // the original behind and duplicated every result layer there.
        // Remove the node from its actual parent group instead.
        QgsLayerTreeNode* parentNode = node->parent();
        if (parentNode != nullptr && QgsLayerTree::isGroup(parentNode))
            QgsLayerTree::toGroup(parentNode)->removeChildNode(node);
    }
#else
    // R2D needs one selectable gas-results layer so building, transportation,
    // and gas results remain concise when visualized together.
    const QString meanResultsUri = pathToResults + "|layername=mean_annual_rate_of_failure";
    auto* importedMeanLayer = theVisualizationWidget->addVectorLayer(
        meanResultsUri, "OpenSRA Gas Network Results", "ogr");
    results_layers.clear();
    if (importedMeanLayer != nullptr)
        results_layers.append(importedMeanLayer);
#endif

    auto mean_layer = findMeanResultsLayer();

    if (mean_layer == nullptr)
    {
        this->errorMessage("Error: no layers could be loaded from the results file "+pathToResults);
        return -1;
    }

    auto data_provider = dynamic_cast<QgsVectorDataProvider*>(mean_layer->dataProvider());

    if(data_provider == nullptr)
    {
        this->errorMessage("Developer error: could not cast to vector data provider");
        return -1;
    }

    auto fieldsList = data_provider->fields();

    if (fieldsList.isEmpty())
    {
        this->errorMessage("Empty field list given by the data provider");
        return -1;
    }

    QStringList finalFieldsList;
    for (const auto& field : fieldsList)
    {
        if (!field.name().contains("case", Qt::CaseInsensitive))
            continue;

        finalFieldsList.push_back(field.name());
    }

#ifdef OpenSRA
    listWidget->clear();
    for (const QString& fieldName : finalFieldsList)
    {
        const int fieldIndex = fieldsList.indexOf(fieldName);
        if (fieldIndex < 0)
            continue;

        QString displayName = fieldsList.at(fieldIndex).displayName();
        displayName.replace("_", " ");
        auto* treeItem = listWidget->addItem(displayName);
        treeItem->setIsCheckable(true);
        treeItem->setProperty("HeaderString", fieldName);
    }
#else
    {
        const QSignalBlocker blocker(resultFieldComboBox);
        resultFieldComboBox->clear();
        for (const QString& fieldName : finalFieldsList)
        {
            const int fieldIndex = fieldsList.indexOf(fieldName);
            if (fieldIndex < 0)
                continue;

            QString displayName = fieldsList.at(fieldIndex).displayName();
            displayName.replace("_", " ");
            resultFieldComboBox->addItem(displayName, fieldName);
        }
    }
#endif

    if (finalFieldsList.isEmpty())
    {
        this->errorMessage("No OpenSRA result fields containing 'case' were found in analysis_summary.gpkg.");
        return -1;
    }

    // get IM source type for determining graduated renderer bin limits
    auto res = this->getSetupConfigParams(pathToResults);
    if (res == -1)
    {
        this->errorMessage("Cannot find parameter(s) in SetupConfig.json to use in Results widget.");
        return res;
    }

#ifdef OpenSRA
    listWidget->show();
    listWidget->checkItem(0);
    listWidget->selectItem(0);
    applyResultField(finalFieldsList.first());
#else
    QgsMapCanvas* mapCanvas = mapViewWidget->mapCanvas();
    mapCanvas->setLayers(QList<QgsMapLayer*>{mean_layer});
    QgsRectangle resultsExtent = mean_layer->extent();
    const QgsCoordinateReferenceSystem canvasCrs = mapCanvas->mapSettings().destinationCrs();
    if (mean_layer->crs().isValid() && canvasCrs.isValid() && mean_layer->crs() != canvasCrs)
    {
        QgsCoordinateTransform extentTransform(mean_layer->crs(), canvasCrs,
                                               QgsProject::instance()->transformContext());
        resultsExtent = extentTransform.transformBoundingBox(resultsExtent);
    }
    mapCanvas->setExtent(resultsExtent);
    mapCanvas->zoomOut();
    mapCanvas->refresh();

    resultFieldComboBox->setCurrentIndex(0);
    applyResultField(resultFieldComboBox->currentData().toString());
#endif

    theVisualizationWidget->zoomToLayer(mean_layer);
    QString name;
    for(auto&& it: results_layers)
    {
        // addVectorInGroup() gives every sublayer the display group name; identify the original
        // sublayer via the provider source URI (...|layername=<table>) instead
        name = it->source();
        if (name.contains("layername=deformation_polygons_crossed"))
            it->setOpacity(0.7);
        if (name.contains("layername=caprocks_with_crossings"))
            it->setOpacity(0.7);
    }

#ifndef OpenSRA
    resultsSplitter->setSizes({700, 400});
    resultsSplitter->show();
#endif

    return 0;
}


int OpenSRAResultsPostProcessor::importResults(const QString& pathToResults)
{
    qDebug() << "OpenSRAResultsPostProcessor: " << pathToResults;

    QString pathToGPKG = pathToResults + QDir::separator() + "analysis_summary.gpkg";
    return this->importResultVisuals(pathToGPKG);

}


void OpenSRAResultsPostProcessor::clear(void)
{
#ifdef OpenSRA
    listWidget->clear();
    listWidget->hide();
#else
    // QTabWidget::removeTab/clear does not delete this persistent page.  Hide
    // its contents so they cannot paint over a subsequently added Building or
    // Transportation results page.
    resultsSplitter->hide();
    resultFieldComboBox->clear();
    resultsTableWidget->clear();
    resultsTableWidget->setRowCount(0);
    resultsTableWidget->setColumnCount(0);
    if (mapViewWidget != nullptr)
    {
        mapViewWidget->mapCanvas()->setLayers(QList<QgsMapLayer*>());
        // Drop the embedded map's current-layer reference before removing the
        // corresponding QgsProject layer below.
        mapViewWidget->clear();
    }
#endif

    for (auto* layer : results_layers)
    {
        if (layer != nullptr)
            QgsProject::instance()->removeMapLayer(layer->id());
    }
    results_layers.clear();

    this->IMSourceType = "Not ShakeMap";
    this->infraType = "below_ground";
    this->initIMSourceType = "Not ShakeMap";
    this->initInfraType = "below_ground";
}


#ifdef OpenSRA
void OpenSRAResultsPostProcessor::handleListSelection(const TreeItem* itemSelected)
{
    if (itemSelected == nullptr)
        return;

    const QString headerString = itemSelected->property("HeaderString").toString();
    if (headerString.isEmpty())
    {
        this->errorMessage("Could not find the result field for " + itemSelected->getName());
        return;
    }

    applyResultField(headerString);
}
#else
void OpenSRAResultsPostProcessor::handleResultSelection(int index)
{
    if (index < 0)
        return;

    applyResultField(resultFieldComboBox->itemData(index).toString());
}
#endif


void OpenSRAResultsPostProcessor::applyResultField(const QString& headerString)
{

    if(headerString.isEmpty())
    {
        return;
    }

    auto res_layer = findMeanResultsLayer();

    if(res_layer == nullptr)
    {
        this->errorMessage("Dev error: Layer is a nullptr in "+QString(__FUNCTION__));
        return;
    }

    auto vector_layer = dynamic_cast<QgsVectorLayer*>(res_layer);

    if(vector_layer == nullptr)
    {
        this->errorMessage("Developer error: could not cast to vector layer in "+QString(__FUNCTION__));
        return;
    }

    auto data_provider = vector_layer->dataProvider();

    // Check to see if that field exists in the layer
    auto idx = data_provider->fieldNameIndex(headerString);

    if(idx == -1)
    {
        this->errorMessage("Could not find the field "+headerString+" in layer "+res_layer->name());
        return;
    }

    auto field = data_provider->fields().at(idx);

    // Every case is a separate field of the same layer - switching case only re-classifies the
    // renderer, it does not change any attribute. QGIS's Identify tool lists every field of the
    // clicked feature, so its output looks frozen when the case changes. Show only the case being
    // mapped, and drop any results already on screen: they are a snapshot taken at click time,
    // which the identify dialog never refreshes on a renderer or field-visibility change.
    this->applyCaseFieldVisibility(vector_layer, headerString);
    this->clearIdentifyResults();

    auto layerRenderer = vector_layer->renderer();
    if(layerRenderer == nullptr)
    {
        this->errorMessage("No layer renderer available in layer "+res_layer->name());
        return;
    }

    if(field.isNumeric())
    {

        // Create a graduated renderer if one does not exist or if IMSourceType or infraType has been updated
        if(layerRenderer->type().compare("graduatedSymbol") != 0 || this->initIMSourceType != this->IMSourceType || this->initInfraType != this->infraType)
        {
            QVector<QPair<double,double>>classBreaks;
            QVector<QColor> colors;
            QVector<QString> labels;

            if (this->IMSourceType == "UCERF" || this->IMSourceType == "UserDefinedGM")
            {
                // rates can be on the order of 1e-6, -7, use log scale
//                classBreaks.append(QPair<double,double>(1.00E+01, 1.00E+03));
//                classBreaks.append(QPair<double,double>(1.00E-00, 1.00E+01));
//                classBreaks.append(QPair<double,double>(1.00E-01, 1.00E+00));
//                classBreaks.append(QPair<double,double>(1.00E-02, 1.00E-01));
//                classBreaks.append(QPair<double,double>(1.00E-03, 1.00E-02));
//                classBreaks.append(QPair<double,double>(1.00E-04, 1.00E-03));
//                classBreaks.append(QPair<double,double>(1.00E-05, 1.00E-04));
//                classBreaks.append(QPair<double,double>(1.00E-06, 1.00E-05));
//                classBreaks.append(QPair<double,double>(0.0     , 1.00E-06));

                classBreaks.append(QPair<double,double>(1.00E-01, 1.00E+05));
                classBreaks.append(QPair<double,double>(1.00E-02, 1.00E-01));
                classBreaks.append(QPair<double,double>(1.00E-03, 1.00E-02));
                classBreaks.append(QPair<double,double>(1.00E-04, 1.00E-03));
                classBreaks.append(QPair<double,double>(1.00E-05, 1.00E-04));
                classBreaks.append(QPair<double,double>(1.00E-06, 1.00E-05));
                classBreaks.append(QPair<double,double>(1.00E-07, 1.00E-06));
                classBreaks.append(QPair<double,double>(1.00E-08, 1.00E-07));
                classBreaks.append(QPair<double,double>(0.0     , 1.00E-08));

                colors.push_back(QColor(158,   1,  66));
                colors.push_back(QColor(220,  73,  75));
                colors.push_back(QColor(248, 142,  82));
                colors.push_back(QColor(253, 212, 129));
                colors.push_back(QColor(254, 254, 190));
                colors.push_back(QColor(213, 238, 155));
                colors.push_back(QColor(134, 206, 164));
                colors.push_back(QColor( 61, 148, 183));
                colors.push_back(QColor( 94,  79, 162));

                labels.append(">1e-1 failure per year");
                labels.append("1e-2 - 1e-1");
                labels.append("1e-3 - 1e-2");
                labels.append("1e-4 - 1e-3");
                labels.append("1e-5 - 1e-4");
                labels.append("1e-6 - 1e-5");
                labels.append("1e-7 - 1e-6");
                labels.append("1e-8 - 1e-7");
                labels.append("<1e-8 failure per year");
            }
            else
            {
                // generally showing just probabilities from 0 to 1 (rate = 1)
//                classBreaks.append(QPair<double,double>(1.0     , 1.00E+03));
                classBreaks.append(QPair<double,double>(0.8     , 1.00E+03));
                classBreaks.append(QPair<double,double>(0.6     , 0.8     ));
                classBreaks.append(QPair<double,double>(0.4     , 0.6     ));
                classBreaks.append(QPair<double,double>(0.2     , 0.4     ));
                classBreaks.append(QPair<double,double>(1.00E-02, 0.2     ));
                classBreaks.append(QPair<double,double>(0.0     , 1.00E-02));

                colors.push_back(QColor(158,   1,  66));
                colors.push_back(QColor(233,  92,  71));
                colors.push_back(QColor(253, 190, 110));
//                colors.push_back(QColor(254, 254, 190));
                colors.push_back(QColor(190, 229, 160));
                colors.push_back(QColor( 83, 173, 173));
                colors.push_back(QColor( 94,  79, 162));

                labels.append(">0.8");
                labels.append("0.6-0.8");
                labels.append("0.4-0.6");
                labels.append("0.2-0.4");
                labels.append("0.01-0.2");
                labels.append("<0.01");
            }

            // if below ground, use line as symbol, otherwise use marker as symbol (e.g., wells, above ground components)
            if (this->infraType == "below_ground")
                // createCustomClassBreakRenderer(const QString attrName, const QVector<QPair<double,double>>& classBreaks, const QVector<QColor>& colors, QgsVectorLayer * vlayer)
//                theVisualizationWidget->createCustomClassBreakRenderer(headerString,vector_layer,Qgis::SymbolType::Line,classBreaks,colors,QVector<QString>(),1.0);
                theVisualizationWidget->createCustomClassBreakRenderer(headerString,vector_layer,Qgis::SymbolType::Line,classBreaks,colors,labels,1.0);
            else
                theVisualizationWidget->createCustomClassBreakRenderer(headerString,vector_layer,Qgis::SymbolType::Marker,classBreaks,colors,QVector<QString>(),2.0);

            // update initIMSourceType and initInfraType
            this->initIMSourceType = this->IMSourceType;
            this->initInfraType = this->infraType;

        }
        else if(auto graduatedRender = dynamic_cast<QgsGraduatedSymbolRenderer*>(layerRenderer))
        {
            graduatedRender->setClassAttribute(headerString);
        }
        else
        {
            this->errorMessage("Unrecognized type of layer renderer available in layer "+res_layer->name());
            return;
        }
    }
    else
    {
        this->statusMessage("TODO: implement category renderer for non-numeric fields in "+QString(__FUNCTION__));
    }

    // setClassAttribute() mutates the live renderer without emitting any
    // change signal, so the canvas keeps serving the previous case's cached
    // rendering; invalidate the layer's cache explicitly.
    vector_layer->triggerRepaint();

    // Keep the legend synchronized with the selected case.
    QString selectedCase = headerString;
#ifdef OpenSRA
    selectedCase.replace("_", " ");
    vector_layer->setName("Mean Annual Rate of Failure - " + selectedCase);
#else
    const int selectedIndex = resultFieldComboBox->findData(headerString);
    if (selectedIndex >= 0)
        selectedCase = resultFieldComboBox->itemText(selectedIndex);
    vector_layer->setName("OpenSRA Gas Network Results - " + selectedCase);
    populateResultsTable(vector_layer, QStringList{headerString});
#endif

    theVisualizationWidget->markDirty();
#ifndef OpenSRA
    if (mapViewWidget != nullptr)
        mapViewWidget->mapCanvas()->refresh();
#endif
}


QgsVectorLayer* OpenSRAResultsPostProcessor::findMeanResultsLayer(void) const
{
    for (auto* layer : results_layers)
    {
        auto* vectorLayer = dynamic_cast<QgsVectorLayer*>(layer);
        if (vectorLayer != nullptr &&
            vectorLayer->source().contains("layername=mean_annual_rate_of_failure", Qt::CaseInsensitive))
            return vectorLayer;
    }

    return dynamic_cast<QgsVectorLayer*>(results_layers.value(0));
}


// Hides every result case except the one being mapped, so that the Identify tool reports the case
// the user selected. The identify dialog skips fields whose editor widget type is "Hidden"
// (QgsIdentifyResultsDialog::addFeature); an empty setup restores the automatic widget choice.
// The hidden fields stay in the layer and remain visible in the attribute table.
void OpenSRAResultsPostProcessor::applyCaseFieldVisibility(QgsVectorLayer* layer, const QString& selectedField)
{
    if(layer == nullptr)
        return;

    const auto fields = layer->fields();

    for(int i = 0; i < fields.count(); ++i)
    {
        const auto fieldName = fields.at(i).name();

        if(!fieldName.contains("case", Qt::CaseInsensitive))
            continue;

        const bool hideField = (fieldName != selectedField);
        const bool isHidden = layer->editorWidgetSetup(i).type() == QStringLiteral("Hidden");

        if(hideField == isHidden)
            continue;

        layer->setEditorWidgetSetup(i, hideField ? QgsEditorWidgetSetup(QStringLiteral("Hidden"), QVariantMap())
                                                 : QgsEditorWidgetSetup());
    }
}


// Clears the Identify Results panel. Its contents are captured when the user clicks a feature and
// are only refreshed for edits to the layer, so after a case switch they would show the previous
// case's field until the user clicks the feature again.
void OpenSRAResultsPostProcessor::clearIdentifyResults(void)
{
    if(theVisualizationWidget == nullptr)
        return;

    auto* qgisApp = theVisualizationWidget->getQgis();

    if(qgisApp == nullptr)
        return;

    auto* identifyTool = qgisApp->identifyMapTool();

    if(identifyTool != nullptr)
        identifyTool->clearResults();
}


#ifndef OpenSRA
void OpenSRAResultsPostProcessor::populateResultsTable(QgsVectorLayer* layer,
                                                       const QStringList& resultFields)
{
    if (layer == nullptr)
        return;

    QStringList headings;
    headings << "Feature ID";
    for (const QString& fieldName : resultFields)
    {
        const int fieldIndex = layer->fields().indexOf(fieldName);
        QString heading = fieldIndex >= 0 ? layer->fields().at(fieldIndex).displayName() : fieldName;
        heading.replace("_", " ");
        headings << heading;
    }

    resultsTableWidget->clear();
    resultsTableWidget->setColumnCount(headings.size());
    resultsTableWidget->setHorizontalHeaderLabels(headings);
    resultsTableWidget->setRowCount(static_cast<int>(layer->featureCount()));

    int row = 0;
    QgsFeature feature;
    QgsFeatureIterator iterator = layer->getFeatures();
    while (iterator.nextFeature(feature))
    {
        resultsTableWidget->setItem(row, 0, new QTableWidgetItem(QString::number(feature.id())));

        for (int column = 0; column < resultFields.size(); ++column)
        {
            const QVariant value = feature.attribute(resultFields.at(column));
            QString valueText = value.toString();
            if (value.canConvert<double>())
            {
                bool isNumber = false;
                const double numericValue = value.toDouble(&isNumber);
                if (isNumber)
                    valueText = QString::number(numericValue, 'g', 6);
            }
            resultsTableWidget->setItem(row, column + 1, new QTableWidgetItem(valueText));
        }
        ++row;
    }

    resultsTableWidget->setRowCount(row);
}
#endif


int OpenSRAResultsPostProcessor::getSetupConfigParams(const QString& pathToResults)
{
    // get path to setup config json
    QFileInfo resultsPathInfo(pathToResults);
    auto resultsPath = resultsPathInfo.absoluteDir().absolutePath();
    QFileInfo workPathInfo(resultsPath);
    auto workPath = workPathInfo.absoluteDir().absolutePath();
    // OpenSRA writes Input/SetupConfig.json. Older R2D-style result bundles use
    // input_data/SetupConfig.json. Probe both layouts so the importer is portable
    // instead of making the result format depend on the application executable.
    const QStringList setupConfigCandidates = {
        QDir(workPath).filePath("Input/SetupConfig.json"),
        QDir(workPath).filePath("input_data/SetupConfig.json")
    };

    QString pathToSetupConfig;
    for (const QString& candidate : setupConfigCandidates)
    {
        if (QFileInfo::exists(candidate))
        {
            pathToSetupConfig = candidate;
            break;
        }
    }

    if (pathToSetupConfig.isEmpty())
    {
        this->errorMessage("Could not find Input/SetupConfig.json beside the selected OpenSRA Results folder.");
        return -1;
    }

    // read from json file
    QFile jsonFile(pathToSetupConfig);
    if (!jsonFile.open(QFile::ReadOnly))
    {
        this->errorMessage("Could not open " + pathToSetupConfig);
        return -1;
    }
    QJsonDocument inputDoc = QJsonDocument::fromJson(jsonFile.readAll());
    QJsonObject jsonObj = inputDoc.object();

    // get IM source type string
    auto IMObject = jsonObj.value("IntensityMeasure").toObject();
    auto IMSourceObject = IMObject.value("SourceForIM").toObject();
    auto IMSourceTypes = IMSourceObject.keys();
    if(IMSourceTypes.isEmpty())
    {
        this->errorMessage("Processing results... SourceForIM in SetupConfig.json is empty.");
        return -1;
    }
    this->IMSourceType = IMSourceTypes.first();

    // get infrastructure type
    auto infraObject = jsonObj.value("Infrastructure").toObject();
    if(infraObject.isEmpty())
    {
        this->errorMessage("Processing results... infraObject in SetupConfig.json is empty.");
        return -1;
    }
    this->infraType = infraObject.value("InfrastructureType").toString();

    return 0;
}
