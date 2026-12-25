#include "FileParser.h"
#include <Me/include/MeParser.h>
#include <Me/include/MeContainer.h>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <algorithm>
#include <unordered_set>
#include <Me/include/MeCharacter.h>
#include <Me/include/MeGlobals.h>
namespace TryAlgebraCore::Trs
{
	namespace Tokens
	{
		constexpr const wchar_t* FormulaStart = L"$$";
		constexpr const wchar_t* ImportParser = L"$ImportParser";
		constexpr const wchar_t* ImportTrs = L"$ImportTrs";
		constexpr const wchar_t* Parser = L"$Parser";
		constexpr const wchar_t* Formulas = L"$Formulas";
		constexpr const wchar_t* Trs = L"$Trs";

		constexpr const wchar_t* Operation = L"$Op";
		constexpr const wchar_t* Leftassoc = L"leftassoc";
		constexpr const wchar_t* Rightassoc = L"rightassoc";
		constexpr const wchar_t* Infix = L"infix";
		constexpr const wchar_t* Prefix = L"prefix";
		constexpr const wchar_t* Postfix = L"postfix";
	}
	namespace {
		void trim(std::wstring& s)
		{
			const auto first = s.find_first_not_of(L" \t\n\r");
			if (first == std::wstring::npos) {
				s.clear();
				return;
			}

			const auto last = s.find_last_not_of(L" \t\n\r");
			s = s.substr(first, last - first + 1);
		}

		std::vector<std::wstring_view> split(
			std::wstring_view str,
			wchar_t separator)
		{
			std::vector<std::wstring_view> result;

			while (true) {
				auto pos = str.find(separator);

				if (pos == std::wstring_view::npos) {
					result.push_back(str);
					break;
				}

				result.push_back(str.substr(0, pos));
				str.remove_prefix(pos + 1);
			}

			return result;
		}

		std::vector<std::vector<std::unique_ptr<TermIntermediate>>> split(
			std::vector<std::unique_ptr<TermIntermediate>>& terms,
			const std::wstring& sepLabel)
		{
			std::vector<std::vector<std::unique_ptr<TermIntermediate>>> res;
			res.emplace_back();
			for (auto& t : terms)
			{
				if (t->label == sepLabel)
				{
					res.emplace_back();
					continue;
				}
				res.back().push_back(std::move(t));
			}
			return res;

		}

		std::optional<int> toInt(std::wstring_view str)
		{
			if (str.empty())
				return std::nullopt;

			bool negative = str.front() == L'-';

			if (negative)
				str.remove_prefix(1);

			if (str.empty())
				return std::nullopt;

			int result = 0;
			const int limit = negative
				? std::numeric_limits<int>::min()
				: -std::numeric_limits<int>::max();

			for (wchar_t ch : str)
			{
				if (ch < L'0' || ch > L'9')
					return std::nullopt;

				int digit = ch - L'0';

				if (result < (limit + digit) / 10)
					return std::nullopt; // Overflow

				result = result * 10 - digit;
			}

			return negative ? result : -result;
		}

		void removeSpaces(std::vector<std::unique_ptr<TermIntermediate>>& terms)
		{
			for (int i = terms.size() - 1; i >= 0; --i)
			{
				auto& t = terms[i];
				removeSpaces(t->children);
				if (t->label == L" ")
				{
					terms.erase(terms.begin() + i);
				}
			}
		}

	}
	namespace
	{
		std::vector<std::wstring> equality(const std::wstring& text)
		{
			// A limit such as x=0 inside an editor element isn't an equality separator.
			auto root = MeParser::parseDocument(text);
			std::vector<std::wstring> parts;
			size_t start = 0;
			auto part = [&](size_t end) {
				auto value = text.substr(start, end - start);
				trim(value);
				if (value.empty()) throw std::invalid_argument("Empty side of equality");
				parts.push_back(std::move(value));
			};
			for (auto& child : root->getChildren())
			{
				auto i = child->getChFrom();
				if (text[i] != L'=' && text[i] != L'\u2192') continue;
				part(i);
				start = child->getChTo();
			}
			part(text.size());
			if (parts.size() < 2) throw std::invalid_argument("Expected an equality");
			return parts;
		}

		std::wstring projectPath(std::wstring text)
		{
			trim(text);
			std::replace(text.begin(), text.end(), L'\\', L'/');
			auto path = std::filesystem::path(text).lexically_normal();
			if (text.empty() || path.has_root_path() || *path.begin() == L"..")
				throw std::invalid_argument("Expected a project-relative import");
			return path.generic_wstring();
		}
	}

	ProjectFile FileParser::parse(const std::wstring& text, const std::wstring& path)
	{
		std::wistringstream stream(text);
		auto nextLine = [&]() {
			std::wstring line;
			while (std::getline(stream, line))
			{
				trim(line);
				if (!line.empty()) return line;
			}
			return std::wstring{};
		};
		const auto header = nextLine();
		if (header == Tokens::Parser)
		{
			m_str = text;
			m_pos = 0;
			if (auto file = handleParserFile())
			{
				file->filePath = path;
				return std::move(*file);
			}
			return std::monostate{};
		}
		if (header != L"$Functions" && header != Tokens::Trs && header != L"$TRS" && header != Tokens::Formulas)
			return std::monostate{};

		FunctionsFile functions{ path };
		TrsFile trs{ path };
		FormulasFile formulas{ path };
		std::wstring name, equation;
		auto finish = [&] {
			if (!name.empty()) formulas.formulas.push_back({ name, equality(equation) });
			name.clear();
			equation.clear();
		};
		for (;;)
		{
			auto line = nextLine();
			if (line.empty()) break;
			if (line.starts_with(L"$Import"))
			{
				if (header != Tokens::Formulas || !name.empty())
					throw std::invalid_argument("Imports belong in the $Formulas header");
				auto pos = line.find_first_of(L" \t");
				auto directive = line.substr(0, pos);
				auto target = projectPath(pos == line.npos ? nextLine() : line.substr(pos));
				if ((directive == Tokens::ImportParser || directive == L"$ImportFunctions") && formulas.parserFilePath.empty())
					formulas.parserFilePath = target;
				else if ((directive == Tokens::ImportTrs || directive == L"$ImportTRS") && formulas.trsFilePath.empty())
					formulas.trsFilePath = target;
				else throw std::invalid_argument("Unknown or duplicate formula import");
			}
			else if (header == L"$Functions")
				functions.declarations += line + L'\n';
			else if (header == Tokens::Formulas)
			{
				if (line.starts_with(Tokens::FormulaStart))
				{
					finish();
					name = line.substr(2);
					trim(name);
					if (name.empty()) throw std::invalid_argument("Expected a name after $$");
				}
				else if (name.empty())
					throw std::invalid_argument("Expected $$ followed by a formula name. Annotate variables inline.");
				else equation += line + L' ';
			}
			else if (line.find(L':') != line.npos)
				throw std::invalid_argument("Annotate variables inline in TRS rules");
			else
			{
				auto sides = equality(line);
				if (sides.size() != 2) throw std::invalid_argument("Expected one rewrite per line");
				trs.rules.emplace_back(std::move(sides[0]), std::move(sides[1]));
			}
		}
		if (header == L"$Functions") return functions;
		if (header != Tokens::Formulas) return trs;
		finish();
		if (formulas.parserFilePath.empty() || formulas.trsFilePath.empty())
			throw std::invalid_argument("Expected $ImportFunctions and $ImportTrs");
		return formulas;
	}

	std::optional<ParserFile> FileParser::handleParserFile()
	{
		ParserFile res;
		res.operatorElaborator = std::make_unique<OperatorElaborator>();
		while (true)
		{
			if (!waitToken(Tokens::Operation))
			{
				break;
			}
			int argsFrom = m_pos;
			if (!waitToken(L":"))
			{
				return std::nullopt;
			}
			auto argumentsStr = m_str.substr(argsFrom, m_pos - 1 - argsFrom);
			auto args = split(argumentsStr, L' ');
			std::unordered_set<std::wstring_view> argsSet(args.begin(), args.end());
			const auto has = [&](std::wstring_view value)
				{
					return argsSet.contains(value);
				};

			std::optional<int> precedence;
			for (auto arg : args)
			{
				if (auto numeric = toInt(arg))
				{
					precedence = numeric;
					break;
				}
			}
			if (!precedence)
			{
				return std::nullopt;
			}
			int opFrom = m_pos;
			waitToken(L"\n");
			auto operatorDefinition = parseToTermIntermediate(m_str.substr(opFrom, m_pos - opFrom));
			removeSpaces(operatorDefinition);
			auto splitByEqualitySign = split(operatorDefinition, L"=");
			if (splitByEqualitySign.size() != 2)
			{
				return std::nullopt;
			}
			if (has(Tokens::Infix) && has(Tokens::Leftassoc))
			{
				auto& lhs = splitByEqualitySign.front();
				if (
					lhs.size() < 3 ||
					lhs.front()->label != MeNames::typeAnnotation ||
					lhs.back()->label != MeNames::typeAnnotation
					)
				{
					return std::nullopt;
				}

				auto parser = std::make_unique<InfixLeftAssocParser>(
					std::move(splitByEqualitySign.front()),
					std::move(splitByEqualitySign.back())
				);
				res.operatorElaborator->addOperatorParser(std::move(parser), precedence.value());
			}
		}
		return res;
	}

	bool FileParser::waitToken(const std::wstring& token)
	{
		int progress = 0;

		while (m_pos < m_str.size())
		{
			wchar_t ch = m_str[m_pos];
			m_pos++;
			if (ch == token[progress])
			{
				++progress;
				if (progress == token.size())
				{
					break;
				}
			}
			else
			{
				progress = 0;
			}
		}
		return progress == token.size();
	}

}
