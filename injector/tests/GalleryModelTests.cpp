#include "InjectorAssetGalleryModel.h"
#include "InjectorGalleryFilterProxy.h"

#include <QApplication>

#include <iostream>

namespace {

bool check(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << message << '\n';
	}
	return condition;
}

tmbi::AssetDraft asset(const QString& path, const QString& dufType)
{
	tmbi::AssetDraft draft;
	draft.relativePath = path;
	draft.dufType = dufType;
	return draft;
}

QString pathAt(const InjectorGalleryFilterProxy& proxy, int row)
{
	return proxy.index(row, InjectorAssetGalleryModel::NameColumn)
		.data(InjectorAssetGalleryModel::RelativePathRole).toString();
}

} // namespace

int main(int argc, char** argv)
{
	QApplication app(argc, argv);
	InjectorAssetGalleryModel model;
	model.setAssets({
		asset(QStringLiteral("Presets/Wearable.duf"), QStringLiteral("wearable")),
		asset(QStringLiteral("Presets/Blank.dsa"), {}),
		asset(QStringLiteral("Presets/Pose.duf"), QStringLiteral("preset_pose")),
	});

	bool ok = true;
	ok &= check(model.headerData(InjectorAssetGalleryModel::DufTypeColumn,
								Qt::Horizontal).toString() == QStringLiteral("DUF File Type"),
				"DUF File Type header is missing");
	ok &= check(model.index(0, InjectorAssetGalleryModel::DufTypeColumn).data().toString()
				== QStringLiteral("wearable"), "DUF type is not displayed");
	ok &= check(model.index(1, InjectorAssetGalleryModel::DufTypeColumn).data().toString().isEmpty(),
				"non-DUF blank type is not displayed as blank");

	InjectorGalleryFilterProxy proxy;
	proxy.setSourceModel(&model);
	proxy.sort(InjectorAssetGalleryModel::DufTypeColumn, Qt::AscendingOrder);
	ok &= check(pathAt(proxy, 0) == QStringLiteral("Presets/Blank.dsa"),
				"blank DUF type does not sort first ascending");
	ok &= check(pathAt(proxy, 1) == QStringLiteral("Presets/Pose.duf"),
				"preset_pose is not sorted consistently");
	ok &= check(pathAt(proxy, 2) == QStringLiteral("Presets/Wearable.duf"),
				"wearable is not sorted consistently");

	proxy.sort(InjectorAssetGalleryModel::DufTypeColumn, Qt::DescendingOrder);
	ok &= check(pathAt(proxy, 0) == QStringLiteral("Presets/Wearable.duf"),
				"descending DUF type sort is incorrect");
	ok &= check(pathAt(proxy, 2) == QStringLiteral("Presets/Blank.dsa"),
				"blank DUF type does not sort last descending");

	return ok ? 0 : 1;
}
