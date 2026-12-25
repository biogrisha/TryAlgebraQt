#pragma once
#include <QAbstractItemModel>
#include <TRS/FormulasSystem.h>
#include <Actions/MatrixScaling.h>
#include <qqml.h>

class MeActionData : public QObject
{
	Q_OBJECT
public:
	explicit MeActionData(QObject* parent = nullptr);
public slots:
	QString type() const;
	QString name() const;
public:
	QString m_type;
	QString m_name;
};

class MeFormulaRes : public MeActionData
{
	Q_OBJECT
public:
	explicit MeFormulaRes(QObject* parent = nullptr);
public slots:
	int partsNum() const;
	int matchedPart() const;
	QVariantList parameters() const;
public:
	TryAlgebraCore::Trs::FormulaRes m_data;
	QString m_filePath;
};

class MatrixScalingData : public MeActionData
{
	Q_OBJECT
public:
	explicit MatrixScalingData(QObject* parent = nullptr);
public slots:
	int rows() const;
	int columns() const;
public:
	TryAlgebraCore::MatrixScaling m_matrixScaling;
};

class MeActionSection : public QObject
{
	Q_OBJECT
public:
	explicit MeActionSection(QObject* parent = nullptr);
public slots:
	QString name() const;
	QList<MeActionData*> actions() const;
public:
	QString m_name;
	QList<MeActionData*> m_actions;
};

class MeActionsModel : public QObject
{
	Q_OBJECT
		QML_ELEMENT
public:
	MeActionsModel() = default;
public slots:
	void update();
	QList<MeActionSection*> sections() const;
	QStringList functionFiles() const;
	QVariantList simplifiers() const;
private:
	QList<MeActionSection*> m_sections;
};
