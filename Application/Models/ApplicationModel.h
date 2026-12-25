#pragma once
#include <QObject>
#include <Models/MeListModel.h>
#include <Models/DocumentsModel.h>
#include <qqml.h>
#include <MathEditor/include/KeyBinding.h>
#include <TRS/FormulasSystem.h>
#include <QFileSystemModel>

class ApplicationModel : public QObject
{
	Q_OBJECT
	QML_ELEMENT
	Q_PROPERTY(QStringList recentFolders READ recentFolders NOTIFY recentFoldersChanged)
public:
	ApplicationModel(QObject* parent = nullptr);
	void setCurrentFolder(QString currentFolder);
	QStringList recentFolders() const;

signals:
	void onNewDoc();
	void recentFoldersChanged();

public slots:
	MeListModel* meListModel();
	DocumentsModel* docModel();
	TryAlgebraCore::KeyBinding* keyBinding();
	TryAlgebraCore::Trs::FormulasSystem* formulasSystem();
	QFileSystemModel* fileSystemModel();
	void removeRecentFolder(const QString& folder);
	QModelIndex fileSystemRootIndex() const;
	QString projectFolder() const;
private:
	MeListModel* m_meListModel;
	DocumentsModel* m_docModel;
	TryAlgebraCore::KeyBinding m_keyBinding;
	TryAlgebraCore::Trs::FormulasSystem m_formulasSystem;
	QFileSystemModel* m_fileSystemModel;
	QString m_projectFolder;
	QModelIndex m_fileSystemRootIndex;
};
