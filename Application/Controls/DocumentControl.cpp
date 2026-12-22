#include "DocumentControl.h"
#include <QUrl>

#include <Application.h>
#include <ApplicationModel.h>
#include <AppGlobal.h>
#include <FilesControl.h>
#include <Models/DocumentsModel.h>
#include <Me/include/MeGlobals.h>
#include <mutex>

DocumentControl::DocumentControl()
{
	DocumentsModel* docModel = AppGlobal::appMod->docModel();
	QObject::connect(docModel, &DocumentsModel::onCurrentDocChanged, this, &DocumentControl::onCurrentDocChanged);
	QObject::connect(docModel, &DocumentsModel::onBeforeDocRemoved, this, &DocumentControl::onBeforeDocRemoved);
}

void DocumentControl::bindMathDocumentItem(MathDocumentCanvas* mathDocument)
{
	//cache math document and wait until it's ready
	m_docCanvas = mathDocument;
	QObject::connect(m_docCanvas, &MathDocumentCanvas::onNodeCreated, this, &DocumentControl::canvasReady, Qt::ConnectionType::DirectConnection);
}

bool DocumentControl::canRenderText(const std::wstring& text) const
{
	// The renderer shares the glyph cache. Release the lock before editing triggers a draw.
	std::lock_guard guard(m_canvasState->mtx());
	auto* ft = AppGlobal::application->getFreeTypeWrap();
	FGlyphId glyph;
	glyph.Height = TryAlgebraCore::g_font_def_height;
	for (wchar_t ch : text)
	{
		if (ch == L' ' || ch == L'\n')
		{
			continue;
		}
		if (!QChar::isPrint(ch) || ch == QChar::ReplacementCharacter)
		{
			return false;
		}
		glyph.Glyph = ch;
		if (!ft->GetGlyphRenderData(glyph))
		{
			return false;
		}
	}
	return true;
}

void DocumentControl::keyInput(int key, QString text, int modifiers)
{
	if (!m_currDoc || !m_isCanvasReady)
	{
		return;
	}

	auto mods = Qt::KeyboardModifiers::fromInt(modifiers);
	mods.setFlag(Qt::KeypadModifier, false);
	if (mods.testFlag(Qt::MetaModifier))
	{
		return;
	}

	if (mods.testFlag(Qt::ControlModifier) && mods.testFlag(Qt::AltModifier))
	{
		auto* kb = AppGlobal::application->applicationModel()->keyBinding();
		switch (key) {
		case Qt::Key_Left:
			kb->addWord(L"left");
			break;
		case Qt::Key_Right:
			kb->addWord(L"right");
			break;
		case Qt::Key_Up:
			kb->addWord(L"up");
			break;
		case Qt::Key_Down:
			kb->addWord(L"down");
			break;
		default:
			if (text.size() == 1 && text.front().isPrint())
			{
				kb->addKey(text.front().unicode());
			}
			else if (key >= Qt::Key_Space && key <= Qt::Key_AsciiTilde)
			{
				kb->addKey(static_cast<wchar_t>(key));
			}
			break;
		}
		return;
	}

	if (mods == Qt::ControlModifier)
	{
		switch (key) {
		case Qt::Key_Z:
			m_currDoc->undo();
			break;
		case Qt::Key_Y:
			m_currDoc->redo();
			break;
		case Qt::Key_C:
			m_currDoc->copy();
			return;
		case Qt::Key_X:
			m_currDoc->cut();
			break;
		case Qt::Key_V:
			m_currDoc->paste();
			break;
		case Qt::Key_A:
			m_currDoc->selectAll();
			break;
		default:
			return;
		}
		m_currDoc->draw();
		updateElements(true, true, true);
		return;
	}

	if (mods != Qt::NoModifier && mods != Qt::ShiftModifier)
	{
		return;
	}

	const bool selecting = mods.testFlag(Qt::ShiftModifier);
	switch (key) {
	case Qt::Key_Left:
		m_currDoc->step(TryAlgebraCore::StepDir::left, selecting);
		break;
	case Qt::Key_Right:
		m_currDoc->step(TryAlgebraCore::StepDir::right, selecting);
		break;
	case Qt::Key_Up:
		m_currDoc->step(TryAlgebraCore::StepDir::up, selecting);
		break;
	case Qt::Key_Down:
		m_currDoc->step(TryAlgebraCore::StepDir::down, selecting);
		break;
	case Qt::Key_Backspace:
		m_currDoc->delBackward();
		break;
	case Qt::Key_Delete:
		m_currDoc->delForward();
		break;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		m_currDoc->type(L"\n");
		break;
	case Qt::Key_Backslash:
	{
		m_currDoc->goToCaret();
		m_currDoc->draw();
		updateElements(true, true, true);
		const auto caretPos = m_currDoc->caretPos();
		emit meListRequested(caretPos.x, caretPos.y);
		return;
	}
	default:
	{
		// Backslash starts a math element and must never enter the parser as raw text.
		if (key >= Qt::Key_Escape || text.size() != 1 || !text.front().isPrint() || text == "\\")
		{
			return;
		}
		auto input = text.toStdWString();
		if (!canRenderText(input))
		{
			return;
		}
		m_currDoc->type(std::move(input));
		break;
	}
	}
	m_currDoc->draw();
	updateElements(true, true, true);
}

void DocumentControl::keyReleased(int key)
{
	if (key != Qt::Key_Control)
	{
		return;
	}

	auto command = AppGlobal::application->applicationModel()->keyBinding()->runCommand();
	if (command && m_currDoc && m_isCanvasReady && canRenderText(*command))
	{
		m_currDoc->applyKeyBinding(std::move(*command));
		m_currDoc->draw();
		updateElements(true, true, true);
	}
}

void DocumentControl::canvasReady()
{
	//caching doc state ptr in MathDocument
	//disconnecting from "renderer ready"
	QObject::disconnect(m_docCanvas, &MathDocumentCanvas::onNodeCreated, this, &DocumentControl::canvasReady);
	QObject::connect(m_docCanvas, &MathDocumentCanvas::onResized, this, &DocumentControl::onResized);
	m_isCanvasReady = true;
	m_canvasState = m_docCanvas->getCanvasState();
}

void DocumentControl::addMeByName(const QString& meName)
{
	if (m_currDoc)
	{
		m_currDoc->typeByName(meName.toStdWString());
		m_currDoc->draw();
		updateElements(true, true, true);
	}
}

void DocumentControl::onCurrentDocChanged()
{
	DocumentsModel* docModel = AppGlobal::appMod->docModel();
	DocumentInfo* docInfo = docModel->currDoc();
	m_currDoc = docInfo->meDoc();
	VisualToolkit vt;
	vt.ft = AppGlobal::application->getFreeTypeWrap();
	vt.mdocState = m_canvasState;
	m_currDoc->setVisualToolkit(vt);
	if (m_isCanvasReady)
	{
		const QSize size = m_docCanvas->getSize();
		m_currDoc->setDocSize({ size.width(), size.height() });
		m_currDoc->markDirty();
		m_currDoc->draw();
		updateElements(true, true, true);
	}
	m_onScrollDataChangedConn.disconnect();
	m_onScrollDataChangedConn = m_currDoc->scrollDataChanged.connect([this](int currentLine, int linesCount, int linesOnScreen)
		{
			emit scrollDataChanged(currentLine, linesCount, linesOnScreen);
		});
	m_onDocUpdated.disconnect();
	m_onDocUpdated = m_currDoc->updated.connect([this]()
		{
			m_currDoc->draw();
			updateElements(true, true, true);
		});
}

void DocumentControl::onBeforeDocRemoved(DocumentInfo* docInfo)
{
	if (m_currDoc == docInfo->meDoc())
	{
		m_currDoc = nullptr;
		clearDocument();
	}
}

void DocumentControl::onResized(const QSize& new_size)
{
	if (!m_currDoc)
	{
		return;
	}
	VisualToolkit vt;
	vt.ft = AppGlobal::application->getFreeTypeWrap();
	vt.mdocState = m_canvasState;
	m_currDoc->setDocSize({ new_size.width(), new_size.height() });
	m_currDoc->markDirty();
	m_currDoc->draw();
	m_docCanvas->update();

}

void DocumentControl::scrollY(bool Up)
{
	if (!m_currDoc)
	{
		return;
	}
	VisualToolkit vt;
	vt.ft = AppGlobal::application->getFreeTypeWrap();
	vt.mdocState = m_canvasState;
	m_currDoc->scroll(Up);
	m_currDoc->draw();
	m_docCanvas->update();
}

void DocumentControl::moveScrollHandle(float newPos)
{
	if (!m_currDoc)
	{
		return;
	}
	float newLine = m_currDoc->textBuffer().getLinesCount() * newPos;
	m_currDoc->setLineFrom(static_cast<int>(newLine));
	m_currDoc->draw();
	m_docCanvas->update();
}

void DocumentControl::mouseBtnDown(float x, float y, Qt::MouseButton button)
{
	if (!m_currDoc)
	{
		return;
	}
	VisualToolkit vt;
	vt.ft = AppGlobal::application->getFreeTypeWrap();
	vt.mdocState = m_canvasState;
	if (button == Qt::MouseButton::LeftButton)
	{
		m_currDoc->stopSelection();
		m_bLmbDown = true;
		m_currDoc->updateSelection({ x,y });
		m_currDoc->draw();
		updateElements(true, false, true);
	}
	else if (button == Qt::MouseButton::RightButton)
	{
		std::wstring str = m_currDoc->getSelectedText();
		if (str.empty())
		{
			return;
		}
		AppGlobal::appMod->formulasSystem()->findFormulas(str);
		auto caretPos = m_currDoc->caretPos();
		emit meActionsRequested(caretPos.x, caretPos.y);
		updateElements(true, true, true);
	}
}

void DocumentControl::mouseBtnUp(float x, float y, Qt::MouseButton button)
{

}

void DocumentControl::mousePosUpdated(float x, float y, Qt::MouseButton button)
{
	if (!m_currDoc)
	{
		return;
	}
	m_currDoc->updateSelection({ x,y });
	VisualToolkit vt;
	vt.ft = AppGlobal::application->getFreeTypeWrap();
	vt.mdocState = m_canvasState;
	m_currDoc->draw();
	updateElements(true, false, true);
}

void DocumentControl::updateElements(bool bRect, bool bText, bool bCaret)
{
	m_docCanvas->update();
}

void DocumentControl::clearDocument()
{
	m_canvasState->clear();
	m_docCanvas->update();
}



