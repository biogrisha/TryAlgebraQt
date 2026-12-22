#include <Me/include/MeCharacter.h>
#include <Me/include/MeGlobals.h>
#include <Helpers/include/MeHelpers.h>
#include <FreeTypeWrap.h>

namespace TryAlgebraCore
{
	MeCharacter::MeCharacter(wchar_t ch)
		:m_ch(ch)
	{
		m_glyph.GlyphId.Glyph = (ch == L' ') ? L'I' : ch;
	}

	void MeCharacter::calculate(VisualToolkit* visual_toolkit)
	{
		uint32_t font_size = std::max(uint32_t(g_font_def_height * m_scaling_factor), g_min_font_size);
		m_glyph.GlyphId.Height = font_size;
		m_glyph.GlyphId.bCompact = true;
		m_glyph.RenderData = visual_toolkit->ft->GetGlyphRenderData(m_glyph.GlyphId);
		const auto reference = MeHelpers::getReferenceLetterMetrics(visual_toolkit, m_scaling_factor);
		if (m_glyph.RenderData)
		{
			auto& metrics = m_glyph.RenderData->metrics;
			const float width = metrics.width / 64.f;
			const float outline_height = metrics.height / 64.f;
			const float bearing_y = metrics.horiBearingY / 64.f;

			// Union the glyph and reference vertical ranges relative to the baseline.
			const float top = std::max(reference.bearingY, bearing_y);
			const float bottom = std::min(reference.bearingY - reference.size.y, bearing_y - outline_height);

			m_size.x = width;
			m_size.y = top - bottom;
			m_glyph_y_offset = top - bearing_y;
			m_bearing_y = top;
		}
		else
		{
			// Keep unsupported characters from existing files selectable and deletable.
			m_size = reference.size;
			m_bearing_y = reference.bearingY;
		}
	}

	void MeCharacter::draw(VisualToolkit* visual_toolkit)
	{
		if (m_ch != L' ' && m_glyph.RenderData)
		{
			m_glyph.Pos = glm::floor(m_pos + glm::vec2{ 0.f, m_glyph_y_offset });
			visual_toolkit->mdocState->at(1).addGlyph(m_glyph);
		}
	}

	std::wstring MeCharacter::getName()
	{
		return std::wstring(1, m_ch);
	}

}
