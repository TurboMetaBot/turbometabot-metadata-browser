#include "RuleViewerDialog.h"
#include <QCloseEvent>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QLabel>
#include <QSplitter>
#include <QSettings>

namespace tmbi {

namespace {
QSettings ruleViewerSettings()
{
    return QSettings(QStringLiteral("TurboMetaBot"), QStringLiteral("Injector"));
}
} // namespace

RuleViewerDialog::RuleViewerDialog(const RulePack& pack, QWidget* parent)
    : QDialog(parent), m_pack(pack)
{
    setWindowTitle(QStringLiteral("Rule Pack Viewer: ") + pack.packId);
    resize(900, 600);
    setupUi();
    populateTree();
}

RuleViewerDialog::~RuleViewerDialog() = default;

void RuleViewerDialog::closeEvent(QCloseEvent* event)
{
    saveExpansionState();
    QDialog::closeEvent(event);
}

void RuleViewerDialog::saveExpansionState() const
{
    QStringList expanded;
    for (int i = 0; i < m_stageTree->topLevelItemCount(); ++i) {
        const QTreeWidgetItem* item = m_stageTree->topLevelItem(i);
        if (item && item->isExpanded()) {
            expanded << item->text(0);
        }
    }
    ruleViewerSettings().setValue(QStringLiteral("RuleViewer/ExpandedStages"), expanded);
}

void RuleViewerDialog::restoreExpansionState()
{
    const QStringList saved =
        ruleViewerSettings().value(QStringLiteral("RuleViewer/ExpandedStages")).toStringList();
    for (int i = 0; i < m_stageTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = m_stageTree->topLevelItem(i);
        if (item && saved.contains(item->text(0))) {
            item->setExpanded(true);
        }
    }
}

void RuleViewerDialog::setupUi()
{
    auto* mainLayout = new QVBoxLayout(this);
    m_splitter = new QSplitter(Qt::Horizontal, this);

    // Left Pane: Tree View for Stages
    m_stageTree = new QTreeWidget(m_splitter);
    m_stageTree->setHeaderLabel(QStringLiteral("Pipeline Stages"));
    m_stageTree->setColumnCount(1);
    m_stageTree->setIndentation(20);

    // Right Pane: Scrollable Card Area
    m_cardScrollArea = new QScrollArea(m_splitter);
    m_cardScrollArea->setWidgetResizable(true);
    m_cardContainer = new QWidget();
    m_cardLayout = new QVBoxLayout(m_cardContainer);
    m_cardLayout->setAlignment(Qt::AlignTop);
    m_cardScrollArea->setWidget(m_cardContainer);

    m_splitter->addWidget(m_stageTree);
    m_splitter->addWidget(m_cardScrollArea);
    m_splitter->setStretchFactor(0, 1);
    m_splitter->setStretchFactor(1, 2);

    mainLayout->addWidget(m_splitter);

    setupConnections();

    // Restore expansion state from QSettings (TMBI-191)
    restoreExpansionState();
}

void RuleViewerDialog::setupConnections()
{
    connect(m_stageTree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        // Clear previous cards
        QLayoutItem* it = m_cardLayout->takeAt(0);
        while (it) {
            QWidget* widget = it->widget();
            if (widget) widget->deleteLater();
            delete it;
            it = m_cardLayout->takeAt(0);
        }

        // Load new stage data from the pack
        QString stageId = item->text(0);
        if (m_pack.stageRoots.contains(stageId)) {
            QVariantMap root = m_pack.stageRoots.value(stageId).toMap();
            
            // Iterate through map and create cards (TMBI-192)
            for (auto it = root.begin(); it != root.end(); ++it) {
                createRuleCard(it.key(), it.value());
            }
        }
    });
}

void RuleViewerDialog::populateTree()
{
    m_stageTree->setDisabled(false);
    
    // Add Pipeline Stages (TMBI-192)
    for (const QString& stage : m_pack.pipeline) {
        auto* item = new QTreeWidgetItem(m_stageTree);
        item->setText(0, stage);
        item->setFont(0, QFont("sans-serif", 10, QFont::Bold));
    }

    // Add Layout stage specifically if it exists in metadata
    if (m_pack.layout.canonicalContentDir != QString()) {
         auto* layoutItem = new QTreeWidgetItem(m_stageTree, QStringList{QStringLiteral("Layout")});
         layoutItem->setText(0, "Layout (Configuration)");
    }
}

void RuleViewerDialog::createRuleCard(const QString& key, const QVariant& value)
{
    // TMBI-193: The "Rule Card" implementation
    auto* card = new QWidget();
    card->setMinimumHeight(50);
    
    // Styling the card to look distinct (TMBI-190)
    auto* cardLayout = new QHBoxLayout(card);
    cardLayout->setContentsMargins(10, 5, 10, 5);

    auto* keyLabel = new QLabel(key);
    keyLabel->setStyleSheet("font-weight: bold; color: #555;"); // Predicate/Key styling
    
    auto* valueLabel = new QLabel(value.toString());
    valueLabel->setWordWrap(true);
    // Action/Value styling (subtle background)
    valueLabel->setStyleSheet("background-color: #f0f0f0; padding: 2px 5px; border-radius: 3px;");

    cardLayout->addWidget(keyLabel);
    cardLayout->addWidget(new QLabel(QStringLiteral(" → ")));
    cardLayout->addWidget(valueLabel);
    cardLayout->addStretch();

    m_cardLayout->addWidget(card);
}

} // namespace tmbi
