#include "InjectorCompatibilityPaths.h"
#include "InjectorCompatibilityTreeDialog.h"

#include <QApplication>
#include <QStandardItemModel>
#include <QTreeView>

#include <iostream>

namespace InjectorCompatibilityPaths {
namespace {
QStringList installed;
QStringList currentPackage;
}

bool hasCachedPaths() { return true; }
const QStringList& cachedPaths() { return installed; }
Source cachedSource() { return Source::Cms; }
QString cachedStatusDetail() { return QStringLiteral("test"); }
QStringList compatibilityPaths() { return installed + currentPackage; }
QStringList refreshCompatibilityPaths() { return compatibilityPaths(); }
QStringList refreshCompatibilityPathsIncludingCms() { return compatibilityPaths(); }
QStringList sessionMintedBases() { return currentPackage; }
} // namespace InjectorCompatibilityPaths

namespace {

bool check(bool condition, const char* message)
{
	if (!condition) std::cerr << message << '\n';
	return condition;
}

QStandardItem* top(QStandardItemModel* model, const QString& label)
{
	if (!model) return nullptr;
	for (int row = 0; row < model->rowCount(); ++row) {
		QStandardItem* item = model->item(row);
		if (item && item->text() == label) return item;
	}
	return nullptr;
}

int countPath(QStandardItem* parent, const QString& path)
{
	if (!parent) return 0;
	int count = parent->data(Qt::UserRole + 1).toString() == path ? 1 : 0;
	for (int row = 0; row < parent->rowCount(); ++row) {
		count += countPath(parent->child(row), path);
	}
	return count;
}

} // namespace

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	bool ok = true;
	InjectorCompatibilityPaths::installed = {
		QStringLiteral("/Genesis 9/Female"), QStringLiteral("/Package B/Root")};
	InjectorCompatibilityPaths::currentPackage = {QStringLiteral("/Package A/Root")};

	InjectorCompatibilityTreeDialog dialog;
	auto* tree = dialog.findChild<QTreeView*>();
	auto* model = tree ? qobject_cast<QStandardItemModel*>(tree->model()) : nullptr;
	ok &= check(model != nullptr, "compatibility tree model missing");
	auto* current = top(model, QStringLiteral("Current Package"));
	auto* cms = top(model, QStringLiteral("Installed CMS"));
	ok &= check(current && cms, "separate Current Package / Installed CMS roots missing");
	ok &= check(countPath(current, QStringLiteral("/Package A/Root")) == 1,
		"active package A base missing");
	ok &= check(countPath(cms, QStringLiteral("/Package A/Root")) == 0,
		"package A base leaked under CMS");

	// Simulate switching drafts without clearing the installed process cache.
	InjectorCompatibilityPaths::currentPackage = {QStringLiteral("/Package B/Root")};
	dialog.loadFromCache();
	current = top(model, QStringLiteral("Current Package"));
	cms = top(model, QStringLiteral("Installed CMS"));
	ok &= check(countPath(current, QStringLiteral("/Package A/Root")) == 0,
		"prior package base survived session switch");
	ok &= check(countPath(current, QStringLiteral("/Package B/Root")) == 1,
		"new active package base missing");
	ok &= check(countPath(cms, QStringLiteral("/Package B/Root")) == 0,
		"active package base was duplicated under CMS");
	return ok ? 0 : 1;
}
