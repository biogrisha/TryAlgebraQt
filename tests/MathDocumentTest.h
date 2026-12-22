#pragma once
#include "TestHelpers.h"
#include "TestGlobals.h"
#include "TestFramework.h"
#include <Me/include/MeGlobals.h>

namespace MathDocumentTest
{
	MYTEST(MissingGlyphsAreSkipped)
	{
		TestFramework::TestData tst{ "MathDocument", "Missing and empty glyph outlines" };
		TestGlobals::ContCalculated fixture(L"");
		FGlyphId glyph;
		glyph.Height = g_font_def_height;
		glyph.Glyph = L' ';
		MY_EQ(fixture.ft.GetGlyphRenderData(glyph) == nullptr, true);
		glyph.Glyph = static_cast<wchar_t>(0xFFFF);
		MY_EQ(fixture.ft.GetGlyphRenderData(glyph) == nullptr, true);
		MY_EQ(fixture.ft.GetGlyphSize(glyph).x, 0.f);

		MathDocument doc;
		doc.setVisualToolkit(fixture.vt);
		doc.setDocSize({ 600, 400 });
		const std::wstring text{ L'A', glyph.Glyph, L' ', L'?' };
		doc.setText(text);
		doc.draw();
		MY_EQ(doc.getText(), text);
		const auto& drawn = fixture.md.at(1).text();
		MY_EQ(drawn.size(), 2u);
		MY_EQ(drawn.back().GlyphId.Glyph, L'?');
	}

	MYTEST(EnterKeepsVisibleLinesInPlace)
	{
		TestFramework::TestData tst{ "MathDocument", "Enter at the end of the document" };
		TestGlobals::ContCalculated fixture(L"");
		MathDocument doc;
		doc.setVisualToolkit(fixture.vt);
		doc.setDocSize({ 600, 400 });
		doc.type(L"M");
		doc.draw();
		for (int i = 0; i < 2; ++i)
		{
			doc.type(L"\n");
			doc.draw();
			MY_EQ(doc.currentLine(), 0);
		}

		// Leave room for the current caret, but not another full line.
		const float height = doc.caretPos().y + g_caret_def_size.y + 4.f;
		doc.setDocSize({ 600, height });
		doc.markDirty();
		doc.draw();
		doc.type(L"\n");
		doc.draw();
		MY_EQ(doc.currentLine(), 1);
		MY_EQ(doc.caretPos().y + g_caret_def_size.y <= height, true);
	}

	MYTEST(ArrowKeysScrollAtViewportEdges)
	{
		TestFramework::TestData tst{ "MathDocument", "Move through a three-line viewport" };
		TestGlobals::ContCalculated fixture(L"");
		MathDocument doc;
		doc.setVisualToolkit(fixture.vt);
		doc.setDocSize({ 600, 400 });
		doc.setText(L"M\nM\nM\nM\nM");
		doc.draw();
		auto move = [&](StepDir dir)
		{
			doc.step(dir);
			doc.draw();
		};
		move(StepDir::down);
		move(StepDir::down);
		const float height = doc.caretPos().y + g_caret_def_size.y + 4.f;
		doc.setDocSize({ 600, height });
		doc.markDirty();
		doc.draw();

		move(StepDir::down);
		MY_EQ(doc.currentLine(), 1);
		move(StepDir::down);
		MY_EQ(doc.currentLine(), 2);
		move(StepDir::up);
		move(StepDir::up);
		MY_EQ(doc.currentLine(), 2);
		move(StepDir::up);
		MY_EQ(doc.currentLine(), 1);

		doc.scroll(false);
		doc.draw();
		MY_EQ(doc.currentLine(), 2);
	}
}
