#include "TextRendering.h"
#include "FreeTypeWrap.h"
#include <VulkanHelpers.h>
void TextRendering::init(FRendering* rendering, FImageBuffer* output, FFreeTypeWrap* ft)
{
	m_ft = ft;
	FImageBufferInfo image_info;
	image_info.Extent = m_extent;
	image_info.UsageFlags |= vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eSampled;
	m_atlas = MyRTTI::MakeTypedUnique<FImageBuffer>(image_info);
	m_atlasRendering.Init(rendering, m_atlas.get());

	m_textFromAtlasRendering.SetAtlas(m_atlas.get());
	m_textFromAtlasRendering.SetOutputImage(output);
	m_textFromAtlasRendering.Init(rendering);
}

void TextRendering::initPLine()
{
	m_atlasRendering.InitPLine();
	m_textFromAtlasRendering.InitPLine();
}

void TextRendering::updateText(std::vector<FGlyphData> documentContent)
{
	std::map<FGlyphId, FGlyphData> atlasContent;
	//for each glyph on the page
	for (auto& glyphData : documentContent)
	{
		glyphData.RenderData = m_ft->GetGlyphRenderData(glyphData.GlyphId);
		if (glyphData.RenderData)
		{
			atlasContent.emplace(glyphData.GlyphId, glyphData);
		}
	}
	m_hasContent = !atlasContent.empty();
	if (!m_hasContent)
	{
		return;
	}
	//create instance data and outline array to pass into shader
	std::vector<FOutlineCurvePoints> outlineData;
	std::vector<FGlyphInstance> atlasInstanceData(atlasContent.size());

	uint32_t maxX = m_extent.width;
	uint32_t maxY = m_extent.height;
	uint32_t currX = 0;
	uint32_t currY = 0;
	uint32_t maxGlyphY = 0;

	int glyphId = 0;
	int curveId = 0;

	for (auto& glyphData : atlasContent)
	{
		auto& metrics = glyphData.second.RenderData->metrics;
		auto width = metrics.width / 64;
		auto height = metrics.height / 64;
		if (currX + width > maxX)
		{
			currX = 0;
			currY += maxGlyphY;
		}
		glyphData.second.RenderData->TextureOffset.x = currX;
		glyphData.second.RenderData->TextureOffset.y = currY;

		atlasInstanceData[glyphId].Offset = glm::vec2(currX, currY);
		atlasInstanceData[glyphId].Size = glm::vec2(width, height);

		currX += width + 5;
		maxGlyphY = std::max<float>(maxGlyphY, height);
		auto& outline = glyphData.second.RenderData->Outline;
		atlasInstanceData[glyphId].StartIndex = curveId;
		atlasInstanceData[glyphId].CurvesCount = outline.size();
		outlineData.insert(outlineData.end(), outline.begin(), outline.end());

		curveId += outline.size();
		glyphId++;
	}

	//Set rendering data in atlas renderer
	m_atlasRendering.SetInstances(atlasInstanceData);
	m_atlasRendering.SetOutlineCurves(outlineData);

	//Set instance data for text renderer
	std::vector<FGlyphSpriteInst> textInstanceData;
	for (auto& glyphData : documentContent)
	{
		if (!glyphData.RenderData)
		{
			continue;
		}
		auto& metrics = glyphData.RenderData->metrics;
		auto width = metrics.width / 64;
		auto height = metrics.height / 64;

		auto& spriteInstance = textInstanceData.emplace_back();
		spriteInstance.Pos = glyphData.Pos;
		spriteInstance.Size = glm::vec2{ width, height };
		spriteInstance.TextureOffset = glyphData.RenderData->TextureOffset;
	}
	m_textFromAtlasRendering.SetInstances(textInstanceData);
}

void TextRendering::render()
{
	if (!m_hasContent)
	{
		return;
	}
	m_atlasRendering.Render(true);
	m_textFromAtlasRendering.Render();
}

void TextRendering::setExtent(const vk::Extent3D& extent)
{
	m_extent = extent;
	if (m_atlas)
	{
		m_atlas->SetExtent(extent);
	}
	m_atlasRendering.SetExtent(extent);
	m_textFromAtlasRendering.SetExtent(extent);
}
