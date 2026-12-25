#pragma once
#include <QObject>
#include <QString>
#include <qqml.h>
#include <Models/MeActionsModel.h>

class MeActionsControl : public QObject
{
	Q_OBJECT
		QML_ELEMENT
public:
	MeActionsControl() = default;
public slots:
	bool annotateTypes(const QString& functionsFile);
	QString simplify(const QString& functionsFile, const QString& trsFile);
	void parse(const QString& parserName);
	void parseInverse(const QString& parserName);
	void applyFormula(MeActionData* actionData, int part);
	void scaleMatrix(MatrixScalingData* actionData, int row, int column);
};
