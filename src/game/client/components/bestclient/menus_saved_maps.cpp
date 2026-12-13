/* Copyright © 2026 BestProject Team */
#include "saved_maps.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/components/menus.h>
#include <game/client/gameclient.h>
#include <game/client/lineinput.h>
#include <game/client/ui.h>
#include <game/client/ui_listbox.h>

#include <cmath>
#include <string>
#include <vector>

namespace
{
void FormatDuration(double Seconds, char *pBuf, size_t BufSize)
{
	if(Seconds <= 0.0)
	{
		str_copy(pBuf, "-", BufSize);
		return;
	}
	const int TotalSec = static_cast<int>(std::round(Seconds));
	const int Hours = TotalSec / 3600;
	const int Mins = (TotalSec % 3600) / 60;
	const int Secs = TotalSec % 60;
	if(Hours > 0)
		str_format(pBuf, BufSize, "%d:%02d:%02d", Hours, Mins, Secs);
	else
		str_format(pBuf, BufSize, "%02d:%02d", Mins, Secs);
}

void FormatStars(int Difficulty, char *pBuf, size_t BufSize)
{
	if(Difficulty <= 0)
	{
		str_copy(pBuf, "-", BufSize);
		return;
	}
	const int Clamped = Difficulty > 5 ? 5 : Difficulty;
	std::string Out;
	for(int i = 0; i < Clamped; ++i)
		Out += "\u2605";
	for(int i = Clamped; i < 5; ++i)
		Out += "\u2606";
	str_format(pBuf, BufSize, "%s (%d/5)", Out.c_str(), Difficulty);
}
}

void CMenus::RenderSavedMaps(CUIRect MainView)
{
	CSavedMaps &SavedMaps = GameClient()->m_SavedMaps;

	// Background panel
	MainView.Draw(ms_ColorTabbarActive, IGraphics::CORNER_B, 10.0f);
	MainView.Margin(10.0f, &MainView);

	static CLineInputBuffered<64> s_SearchInput;
	static CLineInputBuffered<64> s_AddMapInput;
	static CLineInputBuffered<32> s_TagInput;
	static std::string s_ActiveTagFilter;
	static std::string s_SelectedMap;
	static int s_FinishedFilter = 0; // 0 = All, 1 = Finished, 2 = Unfinished
	static CListBox s_ListBox;

	// --- Top Controls Bar ---
	CUIRect TopBar;
	MainView.HSplitTop(22.0f, &TopBar, &MainView);
	MainView.HSplitTop(6.0f, nullptr, &MainView);

	CUIRect SearchRect, AddMapRect, AddMapBtnRect, SaveCurBtnRect, FinishFilterRect, RefreshBtnRect;
	TopBar.VSplitLeft(180.0f, &SearchRect, &TopBar);
	TopBar.VSplitLeft(6.0f, nullptr, &TopBar);

	TopBar.VSplitRight(26.0f, &TopBar, &RefreshBtnRect);
	TopBar.VSplitRight(6.0f, &TopBar, nullptr);
	TopBar.VSplitRight(105.0f, &TopBar, &FinishFilterRect);
	TopBar.VSplitRight(6.0f, &TopBar, nullptr);

	const char *pCurMap = Client()->State() == IClient::STATE_ONLINE ? Client()->ServerInfo().m_aMap : "";
	const bool HasCurrentMap = pCurMap && pCurMap[0] != '\0';
	if(HasCurrentMap)
	{
		TopBar.VSplitRight(140.0f, &TopBar, &SaveCurBtnRect);
		TopBar.VSplitRight(6.0f, &TopBar, nullptr);
	}

	TopBar.VSplitRight(58.0f, &AddMapRect, &AddMapBtnRect);
	AddMapRect.VSplitRight(4.0f, &AddMapRect, nullptr);

	s_SearchInput.SetEmptyText("Buscar mapa...");
	Ui()->DoEditBox(&s_SearchInput, &SearchRect, 11.0f);

	s_AddMapInput.SetEmptyText("Agregar mapa por nombre...");
	Ui()->DoEditBox(&s_AddMapInput, &AddMapRect, 11.0f);

	static CButtonContainer s_AddMapButton;
	if(DoButton_Menu(&s_AddMapButton, "+ Agregar", 0, &AddMapBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, ColorRGBA(0.2f, 0.55f, 0.25f, 0.6f)))
	{
		if(s_AddMapInput.GetString()[0] != '\0')
		{
			if(SavedMaps.AddMap(s_AddMapInput.GetString()))
				s_SelectedMap = s_AddMapInput.GetString();
			s_AddMapInput.Clear();
		}
	}

	if(HasCurrentMap)
	{
		const bool CurSaved = SavedMaps.IsSaved(pCurMap);
		static CButtonContainer s_SaveCurButton;
		const char *pLabel = CurSaved ? "\u2605 Guardado" : "\u2606 Guardar actual";
		const ColorRGBA BtnCol = CurSaved ? ColorRGBA(0.75f, 0.6f, 0.1f, 0.65f) : ColorRGBA(0.2f, 0.45f, 0.7f, 0.6f);
		if(DoButton_Menu(&s_SaveCurButton, pLabel, 0, &SaveCurBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, BtnCol))
		{
			if(SavedMaps.ToggleSaveMap(pCurMap))
				s_SelectedMap = pCurMap;
		}
	}

	static CButtonContainer s_FinishFilterButton;
	const char *apFinishLabels[] = {"Todos", "Finalizados", "Sin finalizar"};
	if(DoButton_Menu(&s_FinishFilterButton, apFinishLabels[s_FinishedFilter], 0, &FinishFilterRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f))
	{
		s_FinishedFilter = (s_FinishedFilter + 1) % 3;
	}

	static CButtonContainer s_RefreshButton;
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	if(DoButton_Menu(&s_RefreshButton, FontIcon::ARROWS_ROTATE, 0, &RefreshBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f))
	{
		SavedMaps.RefreshPlayerFinishes(true);
		for(const auto &Entry : SavedMaps.Entries())
			SavedMaps.RequestMapDetails(Entry.m_Name.c_str(), true);
	}
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	Ui()->DoToolTip(&s_RefreshButton, &RefreshBtnRect, "Actualizar datos de mapas y finalizados");

	// --- Editable Tags Bar ---
	CUIRect TagBar;
	MainView.HSplitTop(22.0f, &TagBar, &MainView);
	MainView.HSplitTop(8.0f, nullptr, &MainView);

	// Right side of tag bar: tag editor (create / rename / delete)
	CUIRect TagChipsArea, TagInputRect, TagAddBtn, TagRenameBtn, TagDelBtn;
	TagBar.VSplitRight(230.0f, &TagChipsArea, &TagInputRect);
	TagChipsArea.VSplitRight(8.0f, &TagChipsArea, nullptr);

	TagInputRect.VSplitRight(24.0f, &TagInputRect, &TagDelBtn);
	TagInputRect.VSplitRight(3.0f, &TagInputRect, nullptr);
	TagInputRect.VSplitRight(52.0f, &TagInputRect, &TagRenameBtn);
	TagInputRect.VSplitRight(3.0f, &TagInputRect, nullptr);
	TagInputRect.VSplitRight(42.0f, &TagInputRect, &TagAddBtn);
	TagInputRect.VSplitRight(4.0f, &TagInputRect, nullptr);

	s_TagInput.SetEmptyText("Etiqueta...");
	Ui()->DoEditBox(&s_TagInput, &TagInputRect, 10.0f);

	static CButtonContainer s_TagAddButton;
	if(DoButton_Menu(&s_TagAddButton, "+ Tag", 0, &TagAddBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f))
	{
		if(s_TagInput.GetString()[0] != '\0')
		{
			SavedMaps.AddGlobalTag(s_TagInput.GetString());
			s_TagInput.Clear();
		}
	}

	static CButtonContainer s_TagRenameButton;
	if(DoButton_Menu(&s_TagRenameButton, "Renom.", 0, &TagRenameBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f))
	{
		if(!s_ActiveTagFilter.empty() && s_TagInput.GetString()[0] != '\0')
		{
			if(SavedMaps.RenameGlobalTag(s_ActiveTagFilter.c_str(), s_TagInput.GetString()))
			{
				s_ActiveTagFilter = s_TagInput.GetString();
				s_TagInput.Clear();
			}
		}
	}
	Ui()->DoToolTip(&s_TagRenameButton, &TagRenameBtn, "Renombra la etiqueta seleccionada con el texto escrito");

	static CButtonContainer s_TagDelButton;
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	if(DoButton_Menu(&s_TagDelButton, FontIcon::TRASH, 0, &TagDelBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, ColorRGBA(0.6f, 0.2f, 0.2f, 0.55f)))
	{
		if(!s_ActiveTagFilter.empty())
		{
			SavedMaps.DeleteGlobalTag(s_ActiveTagFilter.c_str());
			s_ActiveTagFilter.clear();
		}
	}
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	Ui()->DoToolTip(&s_TagDelButton, &TagDelBtn, "Eliminar etiqueta seleccionada");

	// Left side of tag bar: clickable filter chips
	{
		CUIRect Chip;
		TagChipsArea.VSplitLeft(50.0f, &Chip, &TagChipsArea);
		static CButtonContainer s_AllTagBtn;
		const ColorRGBA AllCol = s_ActiveTagFilter.empty() ? ColorRGBA(0.25f, 0.5f, 0.85f, 0.8f) : ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f);
		if(DoButton_Menu(&s_AllTagBtn, "Todas", 0, &Chip, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, AllCol))
			s_ActiveTagFilter.clear();

		static std::vector<CButtonContainer> s_vTagFilterBtns;
		const auto &vTags = SavedMaps.Tags();
		if(s_vTagFilterBtns.size() < vTags.size())
			s_vTagFilterBtns.resize(vTags.size());

		for(size_t i = 0; i < vTags.size(); ++i)
		{
			const float ChipW = std::min(95.0f, std::max(48.0f, TextRender()->TextWidth(10.0f, vTags[i].c_str()) + 14.0f));
			if(TagChipsArea.w < ChipW + 4.0f)
				break;
			TagChipsArea.VSplitLeft(4.0f, nullptr, &TagChipsArea);
			TagChipsArea.VSplitLeft(ChipW, &Chip, &TagChipsArea);

			const bool Active = str_comp_nocase(s_ActiveTagFilter.c_str(), vTags[i].c_str()) == 0;
			const ColorRGBA Col = Active ? ColorRGBA(0.25f, 0.5f, 0.85f, 0.8f) : ColorRGBA(1.0f, 1.0f, 1.0f, 0.25f);
			if(DoButton_Menu(&s_vTagFilterBtns[i], vTags[i].c_str(), 0, &Chip, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, Col))
			{
				s_ActiveTagFilter = Active ? "" : vTags[i];
			}
		}
	}

	// --- Filter Entries ---
	std::vector<const CSavedMaps::SSavedMapEntry *> vpFiltered;
	const char *pSearch = s_SearchInput.GetString();
	for(const auto &Entry : SavedMaps.Entries())
	{
		if(pSearch[0] != '\0' && !str_find_nocase(Entry.m_Name.c_str(), pSearch))
			continue;
		if(!s_ActiveTagFilter.empty() && !SavedMaps.HasTag(Entry.m_Name.c_str(), s_ActiveTagFilter.c_str()))
			continue;

		const auto *pPlayerStatus = SavedMaps.GetPlayerMapStatus(Entry.m_Name.c_str());
		const bool Finished = pPlayerStatus && pPlayerStatus->m_Finished;
		if(s_FinishedFilter == 1 && !Finished)
			continue;
		if(s_FinishedFilter == 2 && Finished)
			continue;

		vpFiltered.push_back(&Entry);
		SavedMaps.RequestMapDetails(Entry.m_Name.c_str());
	}

	// --- Main Split: List (Left) & Details (Right) ---
	CUIRect ListPanel, DetailsPanel;
	MainView.VSplitMid(&ListPanel, &DetailsPanel, 8.0f);

	// Left Panel: ListBox
	int SelectedIdx = -1;
	for(size_t i = 0; i < vpFiltered.size(); ++i)
	{
		if(str_comp_nocase(vpFiltered[i]->m_Name.c_str(), s_SelectedMap.c_str()) == 0)
		{
			SelectedIdx = static_cast<int>(i);
			break;
		}
	}
	if(SelectedIdx == -1 && !vpFiltered.empty())
	{
		SelectedIdx = 0;
		s_SelectedMap = vpFiltered[0]->m_Name;
	}

	char aHeader[64];
	str_format(aHeader, sizeof(aHeader), "Mapas guardados (%d)", static_cast<int>(vpFiltered.size()));
	s_ListBox.DoStart(30.0f, static_cast<int>(vpFiltered.size()), 1, 3, SelectedIdx, &ListPanel);

	std::string MapToRemove;
	static std::vector<CButtonContainer> s_vRowDelBtns;
	if(s_vRowDelBtns.size() < vpFiltered.size())
		s_vRowDelBtns.resize(vpFiltered.size());

	for(size_t i = 0; i < vpFiltered.size(); ++i)
	{
		const auto *pEntry = vpFiltered[i];
		const CListboxItem Item = s_ListBox.DoNextItem(pEntry, SelectedIdx == static_cast<int>(i));
		if(!Item.m_Visible)
			continue;

		CUIRect Row = Item.m_Rect;
		Row.Margin(3.0f, &Row);

		CUIRect StatusIconRect, DelBtnRect, InfoRect;
		Row.VSplitLeft(20.0f, &StatusIconRect, &InfoRect);
		InfoRect.VSplitRight(22.0f, &InfoRect, &DelBtnRect);

		const auto *pPlayerStatus = SavedMaps.GetPlayerMapStatus(pEntry->m_Name.c_str());
		const bool Finished = pPlayerStatus && pPlayerStatus->m_Finished;

		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->TextColor(Finished ? ColorRGBA(0.25f, 0.9f, 0.35f, 1.0f) : ColorRGBA(0.6f, 0.6f, 0.6f, 0.6f));
		Ui()->DoLabel(&StatusIconRect, Finished ? FontIcon::FLAG_CHECKERED : FontIcon::MINUS, 11.0f, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);

		CUIRect TopLine, BottomLine;
		InfoRect.HSplitTop(13.0f, &TopLine, &BottomLine);

		Ui()->DoLabel(&TopLine, pEntry->m_Name.c_str(), 11.0f, TEXTALIGN_ML);

		const auto *pDetails = SavedMaps.GetMapDetails(pEntry->m_Name.c_str());
		char aSub[160];
		if(pDetails && pDetails->m_Loaded)
		{
			char aStars[32];
			FormatStars(pDetails->m_Difficulty, aStars, sizeof(aStars));
			str_format(aSub, sizeof(aSub), "%s | %s | %d pts", pDetails->m_Type.empty() ? "-" : pDetails->m_Type.c_str(), aStars, pDetails->m_Points);
		}
		else if(pDetails && pDetails->m_Loading)
		{
			str_copy(aSub, "Cargando especificaciones...", sizeof(aSub));
		}
		else
		{
			str_copy(aSub, "Sin datos en DDNet", sizeof(aSub));
		}

		TextRender()->TextColor(ColorRGBA(0.75f, 0.8f, 0.85f, 0.9f));
		Ui()->DoLabel(&BottomLine, aSub, 9.0f, TEXTALIGN_ML);
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		if(DoButton_Menu(&s_vRowDelBtns[i], FontIcon::TRASH, 0, &DelBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 3.0f, 0.0f, ColorRGBA(0.6f, 0.2f, 0.2f, 0.45f)))
			MapToRemove = pEntry->m_Name;
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	}

	const int NewSelected = s_ListBox.DoEnd();
	if(NewSelected >= 0 && NewSelected < static_cast<int>(vpFiltered.size()))
		s_SelectedMap = vpFiltered[NewSelected]->m_Name;

	if(!MapToRemove.empty())
	{
		SavedMaps.RemoveMap(MapToRemove.c_str());
		if(str_comp_nocase(s_SelectedMap.c_str(), MapToRemove.c_str()) == 0)
			s_SelectedMap.clear();
		return;
	}

	// Right Panel: Map Details & Tag Assignment
	DetailsPanel.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 6.0f);
	DetailsPanel.Margin(10.0f, &DetailsPanel);

	if(s_SelectedMap.empty() || !SavedMaps.IsSaved(s_SelectedMap.c_str()))
	{
		Ui()->DoLabel(&DetailsPanel, "Selecciona un mapa o agrega uno nuevo para ver sus datos.", 12.0f, TEXTALIGN_MC);
		return;
	}

	CUIRect HeaderRect, SpecRect, TagsSectionRect, ActionsRect;
	DetailsPanel.HSplitTop(24.0f, &HeaderRect, &DetailsPanel);
	DetailsPanel.HSplitTop(6.0f, nullptr, &DetailsPanel);
	DetailsPanel.HSplitBottom(26.0f, &DetailsPanel, &ActionsRect);
	DetailsPanel.HSplitBottom(8.0f, &DetailsPanel, nullptr);
	DetailsPanel.HSplitTop(155.0f, &SpecRect, &TagsSectionRect);

	Ui()->DoLabel(&HeaderRect, s_SelectedMap.c_str(), 16.0f, TEXTALIGN_ML);

	// Specifications Card
	SpecRect.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.22f), IGraphics::CORNER_ALL, 5.0f);
	SpecRect.Margin(8.0f, &SpecRect);

	const auto *pDetails = SavedMaps.GetMapDetails(s_SelectedMap.c_str());
	const auto *pPlayerStatus = SavedMaps.GetPlayerMapStatus(s_SelectedMap.c_str());

	auto RenderSpecRow = [&](const char *pKey, const char *pVal, ColorRGBA ValColor = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f)) {
		CUIRect Row, KeyRect, ValRect;
		SpecRect.HSplitTop(19.0f, &Row, &SpecRect);
		Row.VSplitLeft(115.0f, &KeyRect, &ValRect);
		TextRender()->TextColor(ColorRGBA(0.75f, 0.8f, 0.85f, 1.0f));
		Ui()->DoLabel(&KeyRect, pKey, 11.0f, TEXTALIGN_ML);
		TextRender()->TextColor(ValColor);
		Ui()->DoLabel(&ValRect, pVal, 11.0f, TEXTALIGN_ML);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	};

	char aStars[48], aPoints[32], aMedian[32], aFinishes[64], aPlayerState[96];
	if(pDetails && pDetails->m_Loaded)
	{
		FormatStars(pDetails->m_Difficulty, aStars, sizeof(aStars));
		str_format(aPoints, sizeof(aPoints), "%d pts", pDetails->m_Points);
		FormatDuration(pDetails->m_MedianTime, aMedian, sizeof(aMedian));
		str_format(aFinishes, sizeof(aFinishes), "%d (%d jugadores)", pDetails->m_Finishes, pDetails->m_Finishers);

		RenderSpecRow("Nivel / Tipo:", pDetails->m_Type.empty() ? "-" : pDetails->m_Type.c_str());
		RenderSpecRow("Estrellas:", aStars, ColorRGBA(1.0f, 0.85f, 0.25f, 1.0f));
		RenderSpecRow("Puntos:", aPoints);
		RenderSpecRow("Media de tiempo:", aMedian);
		RenderSpecRow("Mapper:", pDetails->m_Mapper.empty() ? "-" : pDetails->m_Mapper.c_str());
		RenderSpecRow("Finalizaciones:", aFinishes);
	}
	else if(pDetails && pDetails->m_Loading)
	{
		RenderSpecRow("Estado:", "Cargando datos desde DDNet...");
	}
	else
	{
		RenderSpecRow("Estado:", "No se encontraron datos en DDNet.");
	}

	if(pPlayerStatus && pPlayerStatus->m_Finished)
	{
		char aBest[32];
		FormatDuration(pPlayerStatus->m_BestTime, aBest, sizeof(aBest));
		if(pPlayerStatus->m_Rank > 0)
			str_format(aPlayerState, sizeof(aPlayerState), "Finalizado (%s | #%d)", aBest, pPlayerStatus->m_Rank);
		else
			str_format(aPlayerState, sizeof(aPlayerState), "Finalizado (%s)", aBest);
		RenderSpecRow("Tu estado:", aPlayerState, ColorRGBA(0.3f, 0.95f, 0.4f, 1.0f));
	}
	else
	{
		RenderSpecRow("Tu estado:", SavedMaps.IsPlayerFinishesLoaded() ? "No finalizado" : "Cargando perfil...", ColorRGBA(0.95f, 0.55f, 0.35f, 1.0f));
	}

	// Tags Assignment Section
	TagsSectionRect.HSplitTop(8.0f, nullptr, &TagsSectionRect);
	CUIRect TagsTitle;
	TagsSectionRect.HSplitTop(18.0f, &TagsTitle, &TagsSectionRect);
	Ui()->DoLabel(&TagsTitle, "Etiquetas del mapa (clic para asignar/quitar):", 11.0f, TEXTALIGN_ML);

	static std::vector<CButtonContainer> s_vAssignTagBtns;
	const auto &vAllTags = SavedMaps.Tags();
	if(s_vAssignTagBtns.size() < vAllTags.size())
		s_vAssignTagBtns.resize(vAllTags.size());

	CUIRect TagRow;
	TagsSectionRect.HSplitTop(22.0f, &TagRow, &TagsSectionRect);
	for(size_t i = 0; i < vAllTags.size(); ++i)
	{
		const float BtnW = std::min(110.0f, std::max(54.0f, TextRender()->TextWidth(10.0f, vAllTags[i].c_str()) + 16.0f));
		if(TagRow.w < BtnW)
		{
			TagsSectionRect.HSplitTop(4.0f, nullptr, &TagsSectionRect);
			if(TagsSectionRect.h < 22.0f)
				break;
			TagsSectionRect.HSplitTop(22.0f, &TagRow, &TagsSectionRect);
		}
		CUIRect Btn;
		TagRow.VSplitLeft(BtnW, &Btn, &TagRow);
		TagRow.VSplitLeft(4.0f, nullptr, &TagRow);

		const bool Assigned = SavedMaps.HasTag(s_SelectedMap.c_str(), vAllTags[i].c_str());
		const ColorRGBA Col = Assigned ? ColorRGBA(0.2f, 0.65f, 0.35f, 0.75f) : ColorRGBA(1.0f, 1.0f, 1.0f, 0.2f);
		if(DoButton_Menu(&s_vAssignTagBtns[i], vAllTags[i].c_str(), 0, &Btn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, Col))
		{
			SavedMaps.ToggleMapTag(s_SelectedMap.c_str(), vAllTags[i].c_str());
		}
	}

	// Bottom Actions
	CUIRect SearchSrvBtn, RemoveBtn;
	ActionsRect.VSplitMid(&SearchSrvBtn, &RemoveBtn, 8.0f);

	static CButtonContainer s_SearchSrvButton;
	if(DoButton_Menu(&s_SearchSrvButton, "Buscar en servidores", 0, &SearchSrvBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.2f, 0.45f, 0.75f, 0.65f)))
	{
		str_copy(g_Config.m_BrFilterString, s_SelectedMap.c_str(), sizeof(g_Config.m_BrFilterString));
		if(Client()->State() == IClient::STATE_OFFLINE)
			SetMenuPage(PAGE_INTERNET);
		else
			m_GamePage = PAGE_NETWORK;
	}

	static CButtonContainer s_RemoveSelectedButton;
	if(DoButton_Menu(&s_RemoveSelectedButton, "Eliminar mapa", 0, &RemoveBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.65f, 0.2f, 0.2f, 0.65f)))
	{
		SavedMaps.RemoveMap(s_SelectedMap.c_str());
		s_SelectedMap.clear();
	}
}
