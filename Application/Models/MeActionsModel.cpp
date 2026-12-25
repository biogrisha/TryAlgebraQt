#include "MeActionsModel.h"
#include <Modules/DocumentTyping.h>
#include <ApplicationModel.h>
#include <AppGlobal.h>

MeActionData::MeActionData(QObject* parent)
	: QObject(parent)
{

}

QString MeActionData::name() const
{
	return m_name;
}

QString MeActionData::type() const
{
	return m_type;
}

MeActionSection::MeActionSection(QObject* parent)
	:QObject(parent)
{

}

QString MeActionSection::name() const
{
	return m_name;
}

QList<MeActionData*> MeActionSection::actions() const
{
	return m_actions;
}

void MeActionsModel::update()
{

	for (MeActionSection* section : m_sections)
	{
		delete section;
	}
	m_sections.clear();


	auto* doc = AppGlobal::appMod->docModel()->currDoc();
	if (!doc) return;
	std::wstring str = doc->meDoc()->getSelectedText();
	if (str.empty())
	{
		return;
	}

	auto addAction = [](MeActionSection* section, const QString& name, const QString& type)
	{
		auto* action = new MeActionData(section);
		action->m_name = name;
		action->m_type = type;
		section->m_actions.append(action);
	};

	auto* system = AppGlobal::appMod->formulasSystem();
	if (!system->functions().empty())
	{
		auto* section = new MeActionSection(this);
		section->m_name = tr("Expression");
		if (!system->simplifiers().empty())
			addAction(section, tr("Simplify"), QStringLiteral("simplify"));
		addAction(section, tr("Annotate expression with types"), QStringLiteral("annotateTypes"));
		m_sections.append(section);
	}

	//matrix action

	if (auto matrixScaling = TryAlgebraCore::MatrixScaling::tryCreate(str))
	{
		auto* section = new MeActionSection(this);
		section->m_name = QStringLiteral("Matrix");
		MatrixScalingData* action = new MatrixScalingData(section);
		action->m_type = "matrix";
		action->m_name = "Scaling";
		action->m_matrixScaling = std::move(matrixScaling.value());
		section->m_actions.append(action);
		m_sections.append(section);
	}

	const auto& termElaborator = AppGlobal::appMod->formulasSystem()->termElaborators();
	if (!termElaborator.empty())
	{
		auto* section = new MeActionSection(this);
		section->m_name = QStringLiteral("TermElaborator");
		for (const auto& parser : termElaborator)
		{
			addAction(section, QString::fromStdWString(parser.first), QStringLiteral("termElaborator"));
		}
		m_sections.append(section);
	}

	try
	{
		auto locals = DocumentTyping::variables(doc->meDoc()->getText());
		for (auto& file : system->findFormulas(str, locals))
		{
			auto* section = new MeActionSection(this);
			section->m_name = QString::fromStdWString(file.filePath);
			for (auto& formula : file.formulas)
			{
				auto* action = new MeFormulaRes(section);
				action->m_name = QString::fromStdWString(formula.formulaName);
				action->m_type = "formula";
				action->m_filePath = doc->filePath();
				action->m_data = std::move(formula);
				section->m_actions.append(action);
			}
			m_sections.append(section);
		}
	}
	catch (const std::exception& e)
	{
		qWarning() << "Cannot match formulas:" << e.what();
	}
}

QStringList MeActionsModel::functionFiles() const
{
	QStringList files;
	for (auto& [path, parser] : AppGlobal::appMod->formulasSystem()->functions())
		files.append(QString::fromStdWString(path));
	return files;
}

QVariantList MeActionsModel::simplifiers() const
{
	QVariantList result;
	for (auto& rules : AppGlobal::appMod->formulasSystem()->simplifiers())
		result.append(QVariantMap{
			{ "functions", QString::fromStdWString(rules.functionsPath) },
			{ "trs", QString::fromStdWString(rules.trsPath) }
		});
	return result;
}

QList<MeActionSection*> MeActionsModel::sections() const
{
	return m_sections;
}

MeFormulaRes::MeFormulaRes(QObject* parent)
	: MeActionData(parent)
{
}

int MeFormulaRes::partsNum() const
{
	return static_cast<int>(m_data.forms.size());
}

int MeFormulaRes::matchedPart() const
{
	return m_data.matchedPart;
}

QVariantList MeFormulaRes::parameters() const
{
	QVariantList result;
	for (const auto& [name, type] : m_data.parameters)
		result.append(QVariantMap{
			{ "name", QString::fromStdWString(name) },
			{ "type", QString::fromStdWString(type.toString()) }
		});
	return result;
}

MatrixScalingData::MatrixScalingData(QObject* parent)
	: MeActionData(parent)
{
}

int MatrixScalingData::rows() const
{
	return m_matrixScaling.rows();
}

int MatrixScalingData::columns() const
{
	return m_matrixScaling.columns();
}
