#include <TRS/TypedParser.h>
#include <Me/include/MeContainer.h>
#include <Me/include/MeParser.h>
#include <filesystem>
#include <iostream>
#include <codecvt>
#include <fstream>
#include <sstream>
#include <stdexcept>

using namespace TryAlgebraCore;
using namespace TryAlgebraCore::Trs;

namespace
{
	std::wstring load(const std::filesystem::path& path)
	{
		std::wifstream file(path);
		file.imbue(std::locale(std::locale::classic(), new std::codecvt_utf8<wchar_t>));
		if (!file) throw std::runtime_error("Cannot open " + path.string());
		std::wostringstream contents;
		contents << file.rdbuf();
		if (contents.str().empty()) throw std::runtime_error("Empty fixture " + path.string());
		return contents.str();
	}

	auto document(const std::wstring& text)
	{
		TextBuffer buffer;
		buffer.insert(text, 0);
		MeParser parser(buffer, 0);
		auto container = MyRTTI::MakeTypedUnique<MeContainer>();
		while (parser.parseLine(container.get())) {}
		return container;
	}

	TypedParser grammar(const std::wstring& text)
	{
		return TypedParser(*document(text), text);
	}

	std::wstring typeName(const TermType& type)
	{
		auto result = type.name;
		for (auto& arg : type.arguments)
			result += arg.arguments.empty() ? L" " + arg.name : L" (" + typeName(arg) + L")";
		return result;
	}

	std::wstring show(const TypedTerm& term)
	{
		if (term.type.name.empty() || term.type.variable)
			throw std::runtime_error("Unresolved type in output");
		if (term.kind == TypedTerm::Kind::Atom)
			return term.name;
		if (term.kind == TypedTerm::Kind::Abstraction)
		{
			if (term.arguments.size() != 1 || typeName(term.type) != L"Abs Real Real")
				throw std::runtime_error("Expected a real abstraction");
			return L"[" + term.name + L"]" + show(term.arguments.front());
		}
		std::wstring result = term.name + L"(";
		for (size_t i = 0; i < term.arguments.size(); ++i)
		{
			if (i) result += L",";
			result += show(term.arguments[i]);
		}
		return result + L")";
	}

	int run(const TypedParser& parser, const std::filesystem::path& cases)
	{
		std::wistringstream lines(load(cases));
		int count = 0;
		int failed = 0;
		for (std::wstring line; std::getline(lines, line);)
		{
			if (line.empty()) continue;
			const auto arrow = line.find(L" \u2192 ");
			if (arrow == std::wstring::npos) throw std::runtime_error("Missing fixture arrow");
			auto selection = line.substr(0, arrow);
			auto expected = line.substr(arrow + 3);
			auto term = parser.parse(*document(selection), selection);
			if (term)
			{
				if (cases.filename() == "notation-cases.mdoc" && parser.parse(parser.format(*term), {}) != term)
					throw std::runtime_error("Notation round trip failed at line " + std::to_string(count + 1));
				auto markup = term->toMdoc();
				auto rendered = MeParser::parseDocument(markup);
				if (rendered->getChildren().size() != 1 || (*rendered)[0].getChildren().size() != 2 ||
					(*rendered)[0].getChTo() != markup.size())
					throw std::runtime_error("Invalid serialized type annotation");
			}
			auto actual = term ? show(*term) + L" : " + typeName(term->type) : L"reject";
			++count;
			if (actual != expected)
			{
				++failed;
				std::wcerr << cases.filename().wstring() << L" line " << count
					<< L": expected " << expected << L", got " << actual << L'\n';
			}
		}
		if (!count) throw std::runtime_error("Missing test cases");
		std::cout << cases.filename() << ": " << count - failed << "/" << count << " passed\n";
		return failed;
	}
}

int main(int argc, char** argv)
try
{
	if (argc != 2) throw std::runtime_error("Expected fixture directory");
	const std::filesystem::path dir(argv[1]);
	auto parser = grammar(load(dir / "declarations.mdoc"));
	int failed = run(parser, dir / "expressions.mdoc");
	failed += run(grammar(load(dir / "priority.mdoc")), dir / "priority-cases.mdoc");
	auto notation = grammar(load(dir / "notation.mdoc"));
	using Kind = TypedParser::ParserKind;
	const std::vector<TypedParser::ParserInfo> expected{
		{ L"factorial", Kind::Postfix, 4 },
		{ L"power", Kind::InfixRightAssoc, 5 },
		{ L"raised", Kind::Postfix, 5 },
		{ L"slash", Kind::InfixLeftAssoc, 10 },
		{ L"sin", Kind::Function, 10 },
		{ L"derivativeX", Kind::Function, 10 },
		{ L"fraction", Kind::Structured, 10 },
		{ L"neg", Kind::Prefix, 20 },
		{ L"add", Kind::InfixLeftAssoc, 30 },
		{ L"integral", Kind::Context, 40 },
		{ L"scoped", Kind::Context, 40 },
		{ L"definite", Kind::Context, 40 }
	};
	if (notation.parsers() != expected) throw std::runtime_error("Wrong parser selection or order");
	failed += run(notation, dir / "notation-cases.mdoc");
	for (auto invalid : {
		LR"(f(\tp\{Real\,\vr\uni\{a\}\}) : Real bad 10 right)",
		LR"(f(\tp\{Real\,\vr\uni\{a\}\},) : Real bad 10)",
		LR"(\fr\{\tp\{Real\,\vr\uni\{a\}\}\} : Real bad 10)",
		LR"(\tp\{Real\,\vr\uni\{a\}\}+\tp\{Real\,\vr\uni\{b\}\} : Real bad 10)" L"\n\u2192 bad([a]b)",
		LR"(\tp\{Real\,\vr\uni\{a\}\} : Real loop 10)",
		LR"(f(\tp\{Real\,\vr\uni\{a\}\}) : \vr\uni\{T\} unbound 10)",
		LR"(f(\tp\{Real\,\vr\uni\{a\}\}) : Real 10)" })
	{
		try
		{
			grammar(invalid);
			throw std::runtime_error("Accepted invalid declaration");
		}
		catch (const std::invalid_argument&) {}
	}
	return failed ? 1 : 0;
}
catch (const std::exception& e)
{
	std::cerr << e.what() << '\n';
	return 1;
}
