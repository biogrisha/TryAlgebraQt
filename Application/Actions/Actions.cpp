#include "Actions.h"
#include <ApplicationModel.h>
#include <AppGlobal.h>
#include <QFile>
#include <QTextStream>
#include <QString>
#include <string>
#include <QStandardPaths>
#include <QDir>
#include <QDirIterator>

void Actions::openDocument(const QUrl& url)
{
	auto docModel = AppGlobal::appMod->docModel();
	QString filePath = url.toLocalFile();
	if (docModel->isDocumentOpened(filePath))
	{
		docModel->setCurrentDocument(filePath);
		return;
	}
	QFile file(filePath);

	if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
	{
		qCritical() << "Failed to open file:" << url.toLocalFile();
		return;
	}

	QTextStream stream(&file);

	stream.setEncoding(QStringConverter::Utf8);

	QString text = stream.readAll();
	DocumentInfo docInfo(url.toLocalFile(), std::make_unique<TryAlgebraCore::MathDocument>());
	docInfo.meDoc()->setText(text.toStdWString());
	docModel->addDocInfo(std::move(docInfo));
	docModel->setCurrentDocument(url.toLocalFile());
}

QString Actions::compile()
{
	//save open documents
	saveAll();
	//setup bindings
	{
		const QString configDir =
			QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);

		const QString filePath = QDir(configDir).filePath("keybindings.mdoc");
		QFile file(filePath);

		if (file.open(QIODevice::ReadOnly | QIODevice::Text))
		{
			QTextStream stream(&file);
			stream.setEncoding(QStringConverter::Utf8);
			AppGlobal::appMod->keyBinding()->setConfiguration(stream.readAll().toStdWString());
		}
		else if (file.exists())
			qWarning() << "Failed to read key bindings:" << filePath;
	}

	// Publish one complete project snapshot. Working documents contribute only
	// their live variables, read when the user requests actions.
	TryAlgebraCore::Trs::FormulasSystem next;
	try
	{
		auto folder = AppGlobal::appMod->projectFolder();
		QDir project(folder);
		if (!folder.isEmpty())
		{
			for (auto& path : getMdocFiles(folder))
			{
				QFile file(path);
				if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
					return "Cannot read " + path;
				QTextStream stream(&file);
				stream.setEncoding(QStringConverter::Utf8);
				next.addFile(stream.readAll().toStdWString(), project.relativeFilePath(path).toStdWString());
			}
		}
		next.compile();
		*AppGlobal::appMod->formulasSystem() = std::move(next);
		return {};
	}
	catch (const std::exception& e)
	{
		return QString::fromStdWString(next.compilingFile()) + ": " + QString::fromUtf8(e.what());
	}
}

void Actions::saveAll()
{
	DocumentsModel* docModel = AppGlobal::appMod->docModel();
	auto& docs = docModel->documents();
	for (auto& doc : docs)
	{
		QFile file(doc.filePath());
		if (file.open(QIODevice::WriteOnly | QIODevice::Text))
		{
			QTextStream out(&file);
			out << doc.meDoc()->getText();
		}
	}
}

QStringList Actions::getMdocFiles(const QString& folder)
{
	QStringList result;

	QDirIterator it(
		folder,
		{ "*.mdoc" },
		QDir::Files,
		QDirIterator::Subdirectories
	);

	while (it.hasNext())
		result.push_back(it.next());

	return result;
}
