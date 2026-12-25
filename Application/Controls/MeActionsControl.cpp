#include <Controls/MeActionsControl.h>
#include <ApplicationModel.h>
#include <AppGlobal.h>
#include <Models/DocumentsModel.h>
#include <Modules/DocumentTyping.h>
#include <TRS/PatternMatchingHelpers.h>
#include <TRS/ElaborationUtils.h>

bool MeActionsControl::annotateTypes(const QString& functionsFile)
{
	auto* doc = AppGlobal::appMod->docModel()->currDoc();
	auto& parsers = AppGlobal::appMod->formulasSystem()->functions();
	auto it = parsers.find(functionsFile.toStdWString());
	if (!doc || it == parsers.end()) return false;
	try
	{
		auto locals = DocumentTyping::variables(doc->meDoc()->getText());
		auto term = it->second.parse(doc->meDoc()->getSelectedText(), locals);
		if (!term) return false;
		doc->meDoc()->type(term->toMdoc(), true);
		return true;
	}
	catch (const std::exception& e)
	{
		qWarning() << "Cannot annotate selection:" << e.what();
		return false;
	}
}

QString MeActionsControl::simplify(const QString& functionsFile, const QString& trsFile)
{
	auto* doc = AppGlobal::appMod->docModel()->currDoc();
	if (!doc) return tr("Select an expression first.");
	try
	{
		auto* editor = doc->meDoc();
		auto selected = editor->getSelectedText();
		auto locals = DocumentTyping::variables(editor->getText());
		auto result = AppGlobal::appMod->formulasSystem()->simplify(selected, locals,
			{ functionsFile.toStdWString(), trsFile.toStdWString() });
		if (!result) return tr("Cannot simplify this selection with %1.").arg(trsFile);
		if (*result == selected) return tr("No smaller expression found.");
		editor->type(*result, true);
		return {};
	}
	catch (const std::exception& e)
	{
		qWarning() << "Cannot simplify selection:" << e.what();
		return tr("Cannot simplify this selection.");
	}
}

void MeActionsControl::parse(const QString& parserName)
{
	const auto& parsers = AppGlobal::appMod->formulasSystem()->termElaborators();
	auto parser = parsers.find(parserName.toStdWString());
	if (parser != parsers.end())
	{
		auto* currDoc = AppGlobal::appMod->docModel()->currDoc();
		auto selectedText = currDoc->meDoc()->getSelectedText();
		auto term = TryAlgebraCore::Trs::parseToTermIntermediate(selectedText);
		parser->second->applyDirect(term, false);
		std::wstring res = TryAlgebraCore::Trs::ElaborationUtils::termsToString(term);
		currDoc->meDoc()->type(res, true);
	}
}

void MeActionsControl::parseInverse(const QString& parserName)
{
	/*const auto& parsers = AppGlobal::appMod->formulasSystem()->transformers();
	auto parser = parsers.find(parserName.toStdWString());
	if (parser != parsers.end())
	{
		auto* currDoc = AppGlobal::appMod->docModel()->currDoc();
		auto selectedText = currDoc->meDoc()->getSelectedText();
		auto term = TryAlgebraCore::Trs::parseToTermIntermediate(selectedText);
		parser->second->applyAllInverse(term, false);
		std::wstring res;
		TryAlgebraCore::Trs::termIntermediateToStr(term, res);
		currDoc->meDoc()->type(res, true);
	}*/
}

QString MeActionsControl::applyFormula(MeActionData* actionData, int part, const QVariantMap& inputs)
{
	auto* formula = qobject_cast<MeFormulaRes*>(actionData);
	auto* doc = AppGlobal::appMod->docModel()->currDoc();
	if (!formula || !doc || doc->filePath() != formula->m_filePath || doc->meDoc()->getSelectedText().empty())
		return tr("Select the expression again.");
	try
	{
		auto locals = DocumentTyping::variables(doc->meDoc()->getText());
		std::map<std::wstring, std::wstring> values;
		for (auto it = inputs.cbegin(); it != inputs.cend(); ++it)
			values.emplace(it.key().toStdWString(), it.value().toString().trimmed().toStdWString());
		auto result = AppGlobal::appMod->formulasSystem()->instantiate(formula->m_data, part, locals, values);
		if (!result) return tr("Enter an expression of the indicated type using declared variables.");
		doc->meDoc()->type(std::move(*result), true);
		return {};
	}
	catch (const std::exception& e)
	{
		qWarning() << "Cannot apply formula:" << e.what();
		return tr("Cannot apply this formula. Check the expression.");
	}
}

void MeActionsControl::scaleMatrix(MatrixScalingData* actionData, int row, int column)
{
	if (!actionData)
	{
		return;
	}

	const std::wstring scaledMatrix = actionData->m_matrixScaling.scale(row, column);
	if (scaledMatrix.empty())
	{
		return;
	}

	auto* currDoc = AppGlobal::appMod->docModel()->currDoc();
	currDoc->meDoc()->type(scaledMatrix, true);
}
