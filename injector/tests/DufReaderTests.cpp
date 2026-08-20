#include "DufReader.h"

#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool check(bool condition, const char* message)
{
	if (!condition) {
		std::cerr << message << '\n';
	}
	return condition;
}

} // namespace

int main(int argc, char** argv)
{
	QCoreApplication app(argc, argv);
	QTemporaryDir temp;
	if (!temp.isValid()) {
		return 1;
	}

	const QByteArray json = R"JSON({
  "asset_info": {"type":"scene_subset","contributor":{"author":"Tester"}},
  "scene": {"nodes":[
    {"id":"Composite-1","url":"#Composite","name":"Composite","label":"Composite"},
    {"id":"Buckle","url":"/data/Vendor/Product/Buckle.dsf#BuckleNode","parent":"#Composite-1","name":"Buckle","label":"Buckle"},
    {"id":"Options-1","url":"#Options","parent":null,"name":"Options","label":"Options"},
    42
  ]}
})JSON";
	const QString path = temp.filePath(QStringLiteral("fixture.duf"));
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size()) {
		return 1;
	}
	file.close();

	const tmbi::DufFeatures features = tmbi::readDufFeatures(path);
	bool ok = true;
	ok &= check(features.parsed, "fixture did not parse");
	ok &= check(features.assetInfoType == QLatin1String("scene_subset"), "wrong DUF type");
	ok &= check(features.sceneNodes.size() == 3, "non-object scene entry was not ignored");
	if (features.sceneNodes.size() == 3) {
		const auto& root = features.sceneNodes.at(0);
		ok &= check(!root.externalDsf, "local root was classified as external DSF");
		ok &= check(root.url == QLatin1String("#Composite"), "local URL not preserved");

		const auto& child = features.sceneNodes.at(1);
		ok &= check(child.externalDsf, "external DSF node not recognized");
		ok &= check(child.url == QLatin1String("/data/Vendor/Product/Buckle.dsf#BuckleNode"),
					"exact Scene ID was not preserved");
		ok &= check(child.dsfPath == QLatin1String("/data/Vendor/Product/Buckle.dsf"),
					"DSF path not split correctly");
		ok &= check(child.nodeFragment == QLatin1String("BuckleNode"),
					"node fragment not split correctly");
		ok &= check(child.parent == QLatin1String("#Composite-1"), "parent reference lost");

		ok &= check(!features.sceneNodes.at(2).externalDsf,
					"local options node was classified as geometry");
	}
	return ok ? 0 : 1;
}
