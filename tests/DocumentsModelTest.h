#pragma once
#include "TestFramework.h"
#include <Models/DocumentsModel.h>

namespace DocumentsModelTest
{
	MYTEST(CloseActiveTab)
	{
		const TestFramework::TestData tst{ "DocumentsModel", "closing the active tab selects the remaining document" };
		for (int active : { 0, 1 })
		{
			DocumentsModel model;
			model.addDocInfo(DocumentInfo("first", std::make_unique<TryAlgebraCore::MathDocument>()));
			model.addDocInfo(DocumentInfo("second", std::make_unique<TryAlgebraCore::MathDocument>()));
			model.setCurrentDocument(active);
			auto* remaining = model.docInfo(model.index(1 - active))->meDoc();
			TryAlgebraCore::MathDocument* selected = nullptr;
			QObject::connect(&model, &DocumentsModel::onCurrentDocChanged, [&]() {
				auto* current = model.currDoc();
				selected = current ? current->meDoc() : nullptr;
			});

			model.removeDocInfo(active);
			MY_EQ(model.rowCount(), 1);
			MY_EQ(selected == remaining, true);
			MY_EQ(model.data(model.index(0), DocumentsModel::CurrentDoc).toBool(), true);

			model.removeDocInfo(0);
			MY_EQ(model.curDocPath().has_value(), false);
			MY_EQ(model.currDoc() == nullptr, true);
		}
	}

	MYTEST(CloseBackgroundTab)
	{
		const TestFramework::TestData tst{ "DocumentsModel", "closing an earlier tab keeps the active document" };
		DocumentsModel model;
		for (const auto* path : { "first", "second", "third" })
			model.addDocInfo(DocumentInfo(path, std::make_unique<TryAlgebraCore::MathDocument>()));

		model.setCurrentDocument(2);
		int changes = 0;
		QObject::connect(&model, &DocumentsModel::onCurrentDocChanged, [&]() { ++changes; });
		model.removeDocInfo(0);
		MY_EQ(changes, 0);
		MY_EQ(model.data(model.index(1), DocumentsModel::CurrentDoc).toBool(), true);
		MY_EQ(model.curDocPath() == QStringLiteral("third"), true);
	}

	MYTEST(CloseTabByPath)
	{
		const TestFramework::TestData tst{ "DocumentsModel", "closing by path preserves or replaces the selection" };
		DocumentsModel model;
		for (const auto* path : { "first", "second", "third" })
			model.addDocInfo(DocumentInfo(path, std::make_unique<TryAlgebraCore::MathDocument>()));

		model.setCurrentDocument(0);
		model.removeDocInfo("second");
		MY_EQ(model.curDocPath() == QStringLiteral("first"), true);
		model.removeDocInfo("first");
		MY_EQ(model.curDocPath() == QStringLiteral("third"), true);
	}
}
