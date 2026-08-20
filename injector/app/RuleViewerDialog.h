#pragma once

#include <QDialog>
#include <QTreeWidget>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QLabel>
#include <QSplitter>
#include "RulePackLoader.h"

class QCloseEvent;

namespace tmbi {

/**
 * @class RuleViewerDialog
 * @brief A read-only, visual representation of the current RulePack pipeline and stages.
 * 
 * Implements TMBI-190..193.
 */
class RuleViewerDialog : public QDialog
{
    Q_OBJECT

public:
    explicit RuleViewerDialog(const RulePack& pack, QWidget* parent = nullptr);
    ~RuleViewerDialog() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void setupUi();
    void populateTree();
    void createRuleCard(const QString& key, const QVariant& value);
    void setupConnections();
    void saveExpansionState() const;
    void restoreExpansionState();

    const RulePack& m_pack;

    QSplitter* m_splitter;
    QTreeWidget* m_stageTree;
    
    QScrollArea* m_cardScrollArea;
    QWidget* m_cardContainer;
    QVBoxLayout* m_cardLayout;
};

} // namespace tmbi
