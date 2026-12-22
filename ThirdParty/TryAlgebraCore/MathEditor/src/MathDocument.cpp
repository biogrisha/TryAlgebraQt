#include <MathEditor/include/MathDocument.h>
#include <Me/include/MeContainer.h>
#include <Me/include/MeParser.h>
#include <Me/include/MeNewLine.h>
#include <Helpers/include/MeHelpers.h>
#include <FreeTypeWrap.h>
#include <Me/include/MeGlobals.h>
#include <algorithm>
#include <vector>

namespace TryAlgebraCore
{
	MathDocument::MathDocument()
	{
		m_docSize = { 0, 0 };
		m_selection_start = {
			LeafPos(0)
		};
		m_selection_end = {
			LeafPos(0)
		};
		m_container = MyRTTI::MakeTypedUnique<MeContainer>();
		m_container->setScalingFactor(1);
	}

	void MathDocument::setVisualToolkit(const VisualToolkit& visual_toolkit)
	{
		m_visual_toolkit = visual_toolkit;
	}

	void MathDocument::setText(const std::wstring& str)
	{
		m_textBuffer.insert(str, 0);
		markDirty(DirtyState::Text);
	}

	void MathDocument::type(std::wstring str, bool select)
	{
		bool deletedSelection = false;
		//history info
		std::wstring deletedStr;
		MeHelpers::orderPaths(m_selection_start, m_selection_end);
		MeHelpers::trimToCommonContainer(m_selection_start, m_selection_end);
		MePath insertPos = m_selection_start;

		filterInput(str);
		deletedSelection = hasSelection();
		if (deletedSelection)
		{
			deletedStr = deleteSelected();
		}
		LeafPos& from = std::get<LeafPos>(m_selection_start.back());
		m_textBuffer.insert(str, from.pos);
		MeHelpers::propagateMeChange(m_selection_start, str.size());
		if (deletedSelection)
		{
			m_history.recordReplace(insertPos, m_selection_start, str.size(), std::move(deletedStr));
		}
		else
		{
			m_history.recordInsertion(insertPos, m_selection_start, str.size());
		}
		from.pos += str.size();
		m_selection_end = m_selection_start;
		if (select)
		{
			from.pos -= str.size();
		}
		goToCaret();
		m_history.clearRedo();
	}

	void MathDocument::applyKeyBinding(std::wstring str)
	{
		size_t pos = 0;

		auto selectedText = getSelectedText();
		std::wstring mePaste = L'\\' + MeNames::spritePaste + L"\\\\";
		std::wstring meCursor = L'\\' + MeNames::spriteCursorPlacement + L"\\\\";
		while ((pos = str.find(mePaste, pos)) != std::wstring::npos) {
			str.replace(pos, mePaste.size(), selectedText);
			pos += selectedText.size();
		}
		pos = 0;
		std::optional<uint64_t> cursorOffset;
		if (auto pos = str.find(meCursor); pos != std::wstring::npos)
		{
			str.replace(pos, meCursor.size(), L"");
			cursorOffset = str.size() - pos;
		}
		type(std::move(str));
		LeafPos& from = std::get<LeafPos>(m_selection_start.back());
		if (cursorOffset)
		{
			setCaretPos(from.pos - cursorOffset.value());
		}
	}

	void MathDocument::typeByName(const std::wstring& str)
	{
		auto& meTable = MeNames::getMeTable();
		for (auto& me : meTable)
		{
			if (me.first == str)
			{
				type(me.second);
				return;
			}
		}
	}

	void MathDocument::delBackward()
	{
		std::wstring deletedStr;
		MePath oldPath;

		if (hasSelection())
		{
			MeHelpers::orderPaths(m_selection_start, m_selection_end);
			MeHelpers::trimToCommonContainer(m_selection_start, m_selection_end);
			oldPath = m_selection_start;
			deletedStr = deleteSelected();
		}
		else
		{
			step(StepDir::left, true);
			if (hasSelection())
			{
				MeHelpers::orderPaths(m_selection_start, m_selection_end);
				MeHelpers::trimToCommonContainer(m_selection_start, m_selection_end);
				oldPath = m_selection_start;
				deletedStr = deleteSelected();
			}
			else
			{
				return;
			}
		}
		m_selection_end = m_selection_start;
		goToCaret();
		m_history.recordDeletion(oldPath, m_selection_start, std::move(deletedStr));
		m_history.clearRedo();
	}

	void MathDocument::delForward()
	{
		std::wstring deletedStr;
		MePath oldPath;
		if (hasSelection())
		{
			MeHelpers::orderPaths(m_selection_start, m_selection_end);
			MeHelpers::trimToCommonContainer(m_selection_start, m_selection_end);
			oldPath = m_selection_start;
			deletedStr = deleteSelected();
		}
		else
		{
			step(StepDir::right, true);
			if (hasSelection())
			{
				MeHelpers::orderPaths(m_selection_start, m_selection_end);
				MeHelpers::trimToCommonContainer(m_selection_start, m_selection_end);
				oldPath = m_selection_start;
				deletedStr = deleteSelected();
			}
			else
			{
				return;
			}
		}
		m_selection_end = m_selection_start;
		goToCaret();
		m_history.recordDeletion(oldPath, m_selection_start, std::move(deletedStr));
		m_history.clearRedo();
	}

	void MathDocument::step(StepDir dir, bool with_selection)
	{
		if (m_container->getChildren().empty())
		{
			//document is empty
			return;
		}

		//find line number from selection end
		std::optional<uint64_t> line_num
			= m_textBuffer.getLineNumber(MeHelpers::getPosOrFrom(m_selection_end.front()));

		if (!line_num.has_value())
		{
			return;
		}

		const bool outsideLayout = !isLineCalculated(line_num.value());
		if (outsideLayout)
		{
			calcLinesAboveBelow(line_num.value());
		}

		m_container->step(dir, StepFrom::none, m_selection_end);
		if (!with_selection)
		{
			m_selection_start = m_selection_end;
		}
		line_num = m_textBuffer.getLineNumber(MeHelpers::getPosOrFrom(m_selection_end.front()));

		const auto caret = MeHelpers::getCaretData(m_container.get(), m_selection_end);
		if (outsideLayout || line_num < m_lineFrom || line_num >= m_line_to
			|| caret.Pos.y + caret.Size.y > m_docSize.y)
		{
			m_revealCaretLine = line_num;
			markDirty();
			return;
		}
		markDirty(DirtyState::Selection);
	}

	void MathDocument::updateSelection(const glm::vec2& pos)
	{
		if (m_container->getChildren().empty())
		{
			return;
		}
		if (!m_selecting)
		{
			m_selecting = true;
			MePath selection_start;
			if (MeHelpers::getPathAtPos(m_container.get(), pos, selection_start))
			{
				m_selection_start = std::move(selection_start);
			}
		}
		MePath selection_end;
		if (MeHelpers::getPathAtPos(m_container.get(), pos, selection_end))
		{
			m_selection_end = std::move(selection_end);
		}
		markDirty(DirtyState::Selection);
	}

	void MathDocument::stopSelection()
	{
		m_selecting = false;
	}

	void MathDocument::selectAll()
	{
		m_selection_start.clear();
		m_selection_start.push_back(LeafPos{ 0 });
		m_selection_end.clear();
		m_selection_end.push_back(LeafPos{ m_textBuffer.getSize() });
		markDirty(DirtyState::Selection);
	}

	void MathDocument::setCaretPos(int posInText)
	{
		calcLinesAboveBelow(m_textBuffer.getLineNumber(posInText).value());
		m_selection_start = m_selection_end = MeHelpers::textPosToMePath(m_container.get(), posInText).value();
		goToCaret();
	}

	void MathDocument::copy()
	{
		m_copiedText = getSelectedText();
	}

	void MathDocument::cut()
	{
		if (hasSelection())
		{
			copy();
			MeHelpers::orderPaths(m_selection_start, m_selection_end);
			MeHelpers::trimToCommonContainer(m_selection_start, m_selection_end);
			auto oldPath = m_selection_start;
			std::wstring deletedStr = deleteSelected();
			m_selection_end = m_selection_start;
			goToCaret();
			m_history.recordDeletion(oldPath, m_selection_start, std::move(deletedStr));
			m_history.clearRedo();
		}
	}

	void MathDocument::paste()
	{
		type(m_copiedText);
	}

	void MathDocument::layoutLines(int lineCount)
	{
		const int caretLine = std::clamp(m_revealCaretLine.value_or(m_lineFrom), 0, lineCount - 1);
		m_revealCaretLine.reset();
		m_lineFrom = std::min(m_lineFrom, caretLine);

		for (;;)
		{
			m_container = MyRTTI::MakeTypedUnique<MeContainer>();
			MeParser parser(m_textBuffer, std::max(0, m_lineFrom - 1));
			// Keep a line on either side of the viewport for arrow-key navigation.
			if (m_lineFrom > 0 && parser.parseLine(m_container.get()))
			{
				m_container->calcLine(&m_visual_toolkit);
			}
			const float top = m_container->getSize().y;
			std::vector<float> lineBottoms;
			m_line_to = m_lineFrom;
			while (m_line_to < lineCount)
			{
				++m_line_to;
				if (!parser.parseLine(m_container.get()))
				{
					// The empty line after a trailing newline has no elements.
					m_container->addEmptyLine();
					break;
				}
				m_container->calcLine(&m_visual_toolkit);
				lineBottoms.push_back(m_container->getSize().y - top);
				if (lineBottoms.back() > m_docSize.y)
				{
					if (parser.parseLine(m_container.get()))
					{
						m_container->calcLine(&m_visual_toolkit);
					}
					break;
				}
			}

			if (caretLine >= m_line_to)
			{
				// For a long paste, skip directly to the last screen of lines.
				m_lineFrom = caretLine - linesCount() + 1;
				continue;
			}

			m_container->setPos({ 10, -top });
			m_container->calculatePos();
			m_container->setSizeX(std::max(m_docSize.x, m_container->getSize().x));
			m_container->setSizeY(std::max(m_docSize.y + top, m_container->getSize().y));

			if (caretLine == m_lineFrom)
			{
				break;
			}

			// Drop only the leading lines needed to bring the caret into view.
			const auto caret = MeHelpers::getCaretData(m_container.get(), m_selection_end);
			const float overflow = caret.Pos.y + caret.Size.y - m_docSize.y;
			if (overflow <= 0)
			{
				break;
			}
			for (float bottom : lineBottoms)
			{
				++m_lineFrom;
				if (bottom >= overflow || m_lineFrom == caretLine)
				{
					break;
				}
			}
		}
	}

	void MathDocument::draw()
	{
		std::lock_guard<std::mutex> guard(m_visual_toolkit.mdocState->mtx());
		const int lineCount = static_cast<int>(m_textBuffer.getLinesCount());

		if (hasFlag(getDirtyState(), DirtyState::Selection))
		{
			m_visual_toolkit.mdocState->at(0).clear();
			FRectInst background;
			background.Color = { 0.3,0.25,0.3,1 };
			background.Pos = { 0,0 };
			background.Size = m_docSize;
			m_visual_toolkit.mdocState->at(0).addRectangle(background);
		}

		if (hasFlag(getDirtyState(), DirtyState::Text))
		{
			m_visual_toolkit.mdocState->at(1).clear();
			layoutLines(lineCount);
			m_container->draw(&m_visual_toolkit);
		}
		if (hasFlag(getDirtyState(), DirtyState::Selection))
		{
			//draw caret
			auto caret_data = MeHelpers::getCaretData(m_container.get(), m_selection_end);

			FSpriteInstByName sprite;
			sprite.SpriteName = "Caret.png";
			sprite.Pos = caret_data.Pos;
			sprite.Size = caret_data.Size;
			sprite.Alpha = 1;
			m_visual_toolkit.mdocState->at(0).addSprite(sprite);
			if (!m_container->getChildren().empty())
			{
				MeHelpers::highlightSelected(m_container.get(), m_selection_start, m_selection_end, &m_visual_toolkit);
			}
		}

		clearDirty();
		scrollDataChanged(m_lineFrom, lineCount, linesCount());
	}

	bool MathDocument::restoreCaretPos(MeBase* me)
	{
		return false;
	}

	void MathDocument::scroll(bool up)
	{
		auto oldLine = m_lineFrom;
		m_lineFrom += -up + !up;
		m_lineFrom = std::clamp<int>(m_lineFrom, 0, m_textBuffer.getLinesCount() - 1);
		if (m_lineFrom != oldLine)
		{
			m_revealCaretLine.reset();
			markDirty(DirtyState::Selection | DirtyState::Text);
		}
	}

	void MathDocument::setLineFrom(int line)
	{

		line = std::clamp<int>(line, 0, m_textBuffer.getLinesCount() - 1);
		if (line == m_lineFrom)
		{
			return;
		}
		m_lineFrom = line;
		m_revealCaretLine.reset();
		markDirty(DirtyState::Selection | DirtyState::Text);
	}

	std::wstring MathDocument::getText()
	{
		return m_textBuffer.getBuff();
	}

	std::wstring MathDocument::getSelectedText()
	{
		auto selectionStart = m_selection_start;
		auto selectionEnd = m_selection_end;
		MeHelpers::orderPaths(selectionStart, selectionEnd);
		MeHelpers::trimToCommonContainer(selectionStart, selectionEnd);
		int from = std::get<LeafPos>(selectionStart.back()).pos;
		int to = std::get<LeafPos>(selectionEnd.back()).pos;
		return m_textBuffer.getSubstring(from, to);
	}

	const TextBuffer& MathDocument::textBuffer() const
	{
		return m_textBuffer;
	}

	void MathDocument::markDirty()
	{
		markDirty(DirtyState::Selection | DirtyState::Text);
	}

	int MathDocument::linesCount() const
	{
		return m_line_to - m_lineFrom;
	}

	int MathDocument::currentLine() const
	{
		return m_lineFrom;
	}

	void TryAlgebraCore::MathDocument::undo()
	{
		inverseAction(true);
	}

	void TryAlgebraCore::MathDocument::redo()
	{
		inverseAction(false);
	}

	void MathDocument::goToCaret()
	{
		m_revealCaretLine = m_textBuffer.getLineNumber(MeHelpers::getPosOrFrom(m_selection_end.front()));
		markDirty();
	}

	glm::vec2 MathDocument::caretPos() const
	{
		auto caretData = MeHelpers::getCaretData(m_container.get(), m_selection_end);
		return caretData.Pos;
	}

	void MathDocument::inverseAction(bool undo)
	{
		auto actionOpt = m_history.pop(undo);
		if (!actionOpt)
		{
			return;
		}
		if (undo)
		{
			m_history.setUndoMode(false);
		}

		std::visit([this](auto&& action) {
			using T = std::decay_t<decltype(action)>;

			if constexpr (std::is_same_v<T, InvertDelete>) {
				m_selection_start = action.pos;
				std::get<LeafPos>(m_selection_start.back()).pos += action.string.size();
				m_selection_end = m_selection_start;

				m_selecting = false;
				int from = std::get<LeafPos>(action.pos.back()).pos;
				m_textBuffer.insert(action.string, from);
				m_history.recordInsertion(action.posInv, action.pos, action.string.size());
			}
			else if constexpr (std::is_same_v<T, InvertInsert>) {
				m_selection_start = action.pos;
				m_selection_end = action.pos;
				m_selecting = false;
				int from = std::get<LeafPos>(action.pos.back()).pos;
				std::wstring deletedStr = m_textBuffer.getSubstring(from, from + action.size);
				m_textBuffer.del(from, from + action.size);
				m_history.recordDeletion(action.posInv, action.pos, deletedStr);
			}
			else if constexpr (std::is_same_v<T, InvertReplace>) {
				m_selection_start = action.pos;
				std::get<LeafPos>(m_selection_start.back()).pos += action.deletedStr.size();
				m_selection_end = m_selection_start;
				m_selecting = false;
				int from = std::get<LeafPos>(action.pos.back()).pos;
				std::wstring deletedStr = m_textBuffer.getSubstring(from, from + action.insertSize);
				m_textBuffer.del(from, from + action.insertSize);
				m_textBuffer.insert(action.deletedStr, from);
				m_history.recordReplace(action.posInv, action.pos, action.deletedStr.size(), deletedStr);
			}
			}, actionOpt.value());
		if (undo)
		{
			m_history.setUndoMode(true);
		}
		goToCaret();
	}

	void MathDocument::markDirty(DirtyState flags)
	{
		m_dirty_states |= flags;
		updated();
	}

	void MathDocument::clearDirty()
	{
		m_dirty_states = DirtyState::None;
	}

	std::wstring MathDocument::deleteSelected()
	{
		MeHelpers::orderPaths(m_selection_start, m_selection_end);
		MeHelpers::trimToCommonContainer(m_selection_start, m_selection_end);
		int from = std::get<LeafPos>(m_selection_start.back()).pos;
		int to = std::get<LeafPos>(m_selection_end.back()).pos;
		std::wstring deletedString = m_textBuffer.getSubstring(from, to);
		m_textBuffer.del(from, to);
		MeHelpers::propagateMeChange(m_selection_start, from - to);
		return deletedString;
	}

	bool MathDocument::hasSelection()
	{
		return m_selection_end != m_selection_start;
	}

	void MathDocument::calcLinesAboveBelow(int center_line)
	{
		const int firstLine = std::max(0, center_line - 1);
		size_t to = std::min<size_t>(m_textBuffer.getLinesCount(), center_line + 2);

		//clear container
		m_container = MyRTTI::MakeTypedUnique<MeContainer>();
		MeParser parser(m_textBuffer, firstLine);

		//parse and calculate from-to lines
		for (size_t i = firstLine; i < to && parser.parseLine(m_container.get()); ++i)
		{
			m_container->calcLine(&m_visual_toolkit);
		}
		m_container->calculatePos();
	}

	bool MathDocument::isLineCalculated(int line_num)
	{
		//note, that canvas always calculates line above and below if it can
		return line_num <= m_line_to && line_num >= m_lineFrom - 1;
	}

	void MathDocument::filterInput(std::wstring& str)
	{
		if (m_selection_end.size() > 1)
		{
			const std::wstring newLineMe = L"\\" + MeNames::new_line + L"\\\\";
			size_t pos = 0;
			while ((pos = str.find(L'\n', pos)) != std::wstring::npos)
			{
				str.replace(pos, 1, newLineMe);
				pos += newLineMe.size();
			}
		}
	}
}
