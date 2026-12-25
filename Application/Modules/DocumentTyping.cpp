#include "DocumentTyping.h"
#include <Me/include/MeParser.h>
#include <Me/include/MeContainer.h>
#include <QRegularExpression>

TryAlgebraCore::Trs::TypedParser::Variables DocumentTyping::variables(const std::wstring& document)
{
	static const QRegularExpression atom(
		R"(^[\p{L}\p{N}_]+(?:\\sub\\\{.+\\\})?\s*:\s*[\p{L}_\(][^:=]*$)");
	QStringList declarations;
	for (auto& raw : QString::fromStdWString(document).split('\n'))
	{
		auto line = raw.trimmed();
		if (atom.match(line).hasMatch()) declarations.append(line);
	}
	auto source = declarations.join('\n').toStdWString();
	auto root = TryAlgebraCore::MeParser::parseDocument(source);
	return TryAlgebraCore::Trs::TypedParser(*root, source).atoms();
}
