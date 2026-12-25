#include <Me/include/MeParser.h>
#include <stdexcept>
#include <Me/include/MeCharacter.h>
#include <Me/include/MeContainer.h>
#include <Me/include/MeBlock.h>
#include <Me/include/MeNewLine.h>
#include <Me/include/MeGlobals.h>
#include <Me/include/MeFromTo.h>
#include <Me/include/MeVariable.h>
#include <Me/include/MeTerm.h>
#include <Me/include/MeScript.h>
#include <Me/include/MeFraction.h>
#include <Me/include/MeSprite.h>
#include <Me/include/MeBracket.h>
#include <Me/include/MeMatrix.h>
#include <Me/include/MeOverset.h>

namespace TryAlgebraCore
{
	MeParser::MeParser(const TextBuffer& text_buffer, int line_num)
		:m_it(text_buffer, line_num)
	{
		//=========me factory
		m_meFactory.emplace(MeNames::block,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeBlock>();
			});
		m_meFactory.emplace(MeNames::from_to,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeFromTo>();
			});
		m_meFactory.emplace(MeNames::new_line,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeNewLine>();
			});
		m_meFactory.emplace(MeNames::variable,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeVariable>();
			});
		m_meFactory.emplace(MeNames::term,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeTerm>();
			});
		m_meFactory.emplace(MeNames::subscript,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeScript>(ScriptType::Subscript);
			});
		m_meFactory.emplace(MeNames::superscript,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeScript>(ScriptType::Superscript);
			});
		m_meFactory.emplace(MeNames::middlescript,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeScript>(ScriptType::Middlescript);
			});
		m_meFactory.emplace(MeNames::fraction,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeFraction>();
			});
		m_meFactory.emplace(MeNames::spriteCursorPlacement,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeSprite>(MeNames::spriteCursorPlacement);
			});
		m_meFactory.emplace(MeNames::spritePaste,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeSprite>(MeNames::spritePaste);
			});
		m_meFactory.emplace(MeNames::matrix,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeMatrix>();
			});
		m_meFactory.emplace(MeNames::overset,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeOverset>();
			});
		m_meFactory.emplace(MeNames::typeAnnotation,
			[]()
			{
				return MyRTTI::MakeTypedUnique<MeOverset>();
			});

		//=========ch factory 
		auto addBracket = [&, this](wchar_t brOpen, wchar_t brClose)
			{

				m_chFactory.emplace(brOpen,
					[brOpen]()
					{
						return MyRTTI::MakeTypedUnique<MeBracket>(brOpen);
					});
				m_chFactory.emplace(brClose,
					[brClose]()
					{
						return MyRTTI::MakeTypedUnique<MeBracket>(brClose);
					});
			};
		addBracket(L'[', L']');
		addBracket(L'{', L'}');
		addBracket(L'(', L')');
		addBracket(L'<', L'>');

	}

	bool MeParser::parseLine(MeBase* container)
	{
		m_parent = container;
		if (m_it.isEnd())
		{
			return false;
		}
		parse(true);
		return true;
	}

	std::unique_ptr<MeContainer> MeParser::parseDocument(const std::wstring& text)
	{
		TextBuffer buffer;
		buffer.insert(text, 0);
		MeParser parser(buffer, 0);
		auto root = MyRTTI::MakeTypedUnique<MeContainer>();
		parser.m_parent = root.get();
		if (parser.parse(false) != ParsingResult::end)
			throw std::invalid_argument("Unexpected field separator in .mdoc");
		return root;
	}

	MeParser::ParsingResult MeParser::parse(bool parse_one_line)
	{
		m_parent->setChTo(m_it.getChId());
		while (true)
		{
			if (m_it.isEnd())
			{
				return ParsingResult::end;
			}
			wchar_t ch = m_it.next();

			if (ch == L'\n')
			{
				auto me = MyRTTI::MakeTypedUnique<MeNewLine>();
				me->setParent(m_parent);
				me->setChFrom(m_it.getChId() - 1);
				me->setChTo(m_it.getChId());
				m_parent->addChild(std::move(me));
				if (parse_one_line)
				{
					return ParsingResult::end_line;
				}
			}
			else if (ch == '\\')
			{
				if (auto next_ch = m_it.lookAhead(0))
				{
					if (*next_ch == L',')
					{
						//next child
						//go up the stack
						m_it.next();
						return ParsingResult::next_child;
					}
					else if (*next_ch == L'}')
					{
						//end children
						// go up the stack
						m_it.next();
						return ParsingResult::end_children;
					}
				}
				consumeMe();
			}
			else
			{
				auto me = make(ch);
				me->setParent(m_parent);
				me->setChFrom(m_it.getChId() - 1);
				me->setChTo(m_it.getChId());
				m_parent->addChild(std::move(me));
			}
		}
	}

	void MeParser::consumeMe()
	{
		std::wstring me_name;
		size_t ch_from = m_it.getChId() - 1;
		while (true)
		{
			if (m_it.isEnd()) throw std::invalid_argument("Unterminated .mdoc element");
			wchar_t ch = m_it.next();
			if (ch == L'\\')
			{
				auto new_me = make(me_name);
				if (!new_me || m_it.isEnd()) throw std::invalid_argument("Invalid .mdoc element");
				m_current = new_me.get();
				m_parent->addChild(std::move(new_me));
				m_current->setChFrom(ch_from);
				m_current->setParent(m_parent);
				if (auto next_ch = m_it.lookAhead(0))
				{
					if (*next_ch == L'{')
					{
						m_it.next();
						startChildren();
					}
					else if (*next_ch == L'\\')
					{
						m_it.next();
					}
					else
					{
						consumeMeta();
					}
				}
				m_current->setChTo(m_it.getChId());
				return;
			}
			me_name += ch;
		}
	}

	void MeParser::consumeMeta()
	{
		std::wstring str;
		while (true)
		{
			if (m_it.isEnd()) throw std::invalid_argument("Unterminated .mdoc metadata");
			wchar_t ch = m_it.next();
			if (ch == L'\\')
			{
				if (auto next = m_it.lookAhead(0))
				{
					if (*next == L'{')
					{
						m_current->setMeta(str);
						m_it.next();
						startChildren();
						return;
					}
					else if (*next == L'\\')
					{
						m_current->setMeta(str);
						m_it.next();
						return;
					}

				}
			}
			str += ch;
		}
	}

	void MeParser::startChildren()
	{
		MeBase* parent = m_parent;
		MeBase* current = m_current;
		while (true)
		{
			auto cont = MyRTTI::MakeTypedUnique<MeContainer>();
			cont->setChFrom(m_it.getChId());
			cont->setParent(current);
			m_parent = cont.get();
			current->addChild(std::move(cont));
			auto result = parse(false);
			if (result == ParsingResult::end) throw std::invalid_argument("Unclosed .mdoc element");
			if (result == ParsingResult::end_children)
			{
				break;
			}

		}
		m_current = current;
		m_parent = parent;
	}

	std::unique_ptr<MeBase> MeParser::make(const std::wstring& name)
	{
		auto found = m_meFactory.find(name);
		if (found != m_meFactory.end())
		{
			return found->second();
		}
		return std::unique_ptr<MeBase>();
	}

	std::unique_ptr<MeBase> MeParser::make(wchar_t ch)
	{
		auto found = m_chFactory.find(ch);
		if (found != m_chFactory.end())
		{
			return found->second();
		}
		return MyRTTI::MakeTypedUnique<MeCharacter>(ch);
	}

}
