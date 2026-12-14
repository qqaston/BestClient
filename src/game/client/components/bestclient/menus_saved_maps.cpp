/* Copyright © 2026 BestProject Team */
#include "saved_maps.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <game/client/components/chat.h>
#include <game/client/components/menus.h>
#include <game/client/components/voting.h>
#include <game/client/gameclient.h>
#include <game/client/lineinput.h>
#include <game/client/ui.h>
#include <game/client/ui_listbox.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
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
	const int Clamped = std::clamp(Difficulty, 0, 5);
	std::string Out;
	for(int i = 0; i < Clamped; ++i)
		Out += "\u2605";
	for(int i = Clamped; i < 5; ++i)
		Out += "\u2606";
	str_format(pBuf, BufSize, "%s (%d/5)", Out.c_str(), Difficulty);
}

std::string_view TrimView(std::string_view View)
{
	while(!View.empty() && (View.front() == ' ' || View.front() == '\t' || View.front() == '\r' || View.front() == '\n'))
		View.remove_prefix(1);
	while(!View.empty() && (View.back() == ' ' || View.back() == '\t' || View.back() == '\r' || View.back() == '\n'))
		View.remove_suffix(1);
	return View;
}

bool LooksLikeSeparatorLine(std::string_view View)
{
	if(View.empty())
		return true;
	for(const std::string_view Marker : {"---", "===", "───", "═══", "***", "___"})
	{
		if(View.find(Marker) != std::string_view::npos)
			return true;
	}
	return false;
}
}

bool CMenus::ExtractVoteMapName(const char *pDescription, std::string &OutMapName) const
{
	OutMapName.clear();
	if(pDescription == nullptr || pDescription[0] == '\0' || str_has_cc(pDescription))
		return false;

	std::string_view Desc = TrimView(pDescription);
	if(LooksLikeSeparatorLine(Desc))
		return false;

	const auto IsKnownMap = [&](const std::string &Candidate) {
		if(Candidate.empty() || Candidate.size() >= MAX_MAP_LENGTH)
			return false;
		if(GameClient()->m_SavedMaps.IsSaved(Candidate.c_str()))
			return true;
		CServerMapPreview::SMapCatalogInfo Info;
		return m_ServerMapPreview.LookupCatalog(Candidate.c_str(), Info);
	};

	const auto TryStripMapSuffix = [&](std::string_view View) -> std::string {
		View = TrimView(View);
		const size_t Sep = View.rfind(" | ");
		if(Sep != std::string_view::npos)
		{
			const std::string Left(TrimView(View.substr(0, Sep)));
			if(IsKnownMap(Left))
				return Left;
			const size_t ByAt = std::string_view(Left).rfind(" by ");
			if(ByAt != std::string_view::npos && ByAt > 0)
			{
				const std::string BeforeBy(TrimView(std::string_view(Left).substr(0, ByAt)));
				if(!BeforeBy.empty())
					return BeforeBy;
			}
			return Left;
		}
		return std::string(View);
	};

	for(const std::string_view Prefix : {"Map: ", "Change map to ", "change_map "})
	{
		if(Desc.starts_with(Prefix))
		{
			std::string Candidate = TryStripMapSuffix(Desc.substr(Prefix.size()));
			if(!Candidate.empty() && Candidate.size() < MAX_MAP_LENGTH)
			{
				OutMapName = std::move(Candidate);
				return true;
			}
			return false;
		}
	}

	const size_t LastSep = Desc.rfind(" | ");
	if(LastSep != std::string_view::npos)
	{
		const std::string_view Suffix = TrimView(Desc.substr(LastSep + 3));
		const bool LooksLikeRating =
			Suffix.find("/5") != std::string_view::npos ||
			Suffix.find("\u2605") != std::string_view::npos ||
			Suffix.find("\u2606") != std::string_view::npos ||
			Suffix.find("pts") != std::string_view::npos;
		if(LooksLikeRating)
		{
			const std::string Left(TrimView(Desc.substr(0, LastSep)));
			if(IsKnownMap(Left))
			{
				OutMapName = Left;
				return true;
			}
			const size_t ByAt = std::string_view(Left).rfind(" by ");
			if(ByAt != std::string_view::npos && ByAt > 0)
			{
				std::string BeforeBy(TrimView(std::string_view(Left).substr(0, ByAt)));
				if(!BeforeBy.empty() && BeforeBy.size() < MAX_MAP_LENGTH)
				{
					OutMapName = std::move(BeforeBy);
					return true;
				}
			}
			if(!Left.empty() && Left.size() < MAX_MAP_LENGTH)
			{
				OutMapName = Left;
				return true;
			}
		}
	}

	const std::string Exact(Desc);
	if(IsKnownMap(Exact))
	{
		OutMapName = Exact;
		return true;
	}

	const size_t FirstSep = Desc.find(" | ");
	if(FirstSep != std::string_view::npos)
	{
		const std::string Left(TrimView(Desc.substr(0, FirstSep)));
		if(IsKnownMap(Left))
		{
			OutMapName = Left;
			return true;
		}
		const size_t ByAt = std::string_view(Left).rfind(" by ");
		if(ByAt != std::string_view::npos && ByAt > 0)
		{
			const std::string BeforeBy(TrimView(std::string_view(Left).substr(0, ByAt)));
			if(IsKnownMap(BeforeBy))
			{
				OutMapName = BeforeBy;
				return true;
			}
		}
	}

	return false;
}

int CMenus::FindVoteOptionIndexForMap(const char *pMapName) const
{
	if(Client()->State() != IClient::STATE_ONLINE || pMapName == nullptr || pMapName[0] == '\0')
		return -1;

	int Idx = 0;
	for(const CVoteOptionClient *pOption = GameClient()->m_Voting.FirstOption(); pOption; pOption = pOption->m_pNext, ++Idx)
	{
		if(str_comp_nocase(pOption->m_aDescription, pMapName) == 0)
			return Idx;
		std::string Extracted;
		if(ExtractVoteMapName(pOption->m_aDescription, Extracted) && str_comp_nocase(Extracted.c_str(), pMapName) == 0)
			return Idx;
	}
	return -1;
}

bool CMenus::VoteMapFromSaved(const char *pMapName)
{
	if(Client()->State() != IClient::STATE_ONLINE || pMapName == nullptr || pMapName[0] == '\0')
		return false;

	const int OptIdx = FindVoteOptionIndexForMap(pMapName);
	if(OptIdx >= 0)
	{
		GameClient()->m_Voting.CallvoteOption(OptIdx, "");
	}
	else
	{
		char aCmd[256];
		str_format(aCmd, sizeof(aCmd), "/map %s", pMapName);
		GameClient()->m_Chat.SendChat(0, aCmd);
	}
	SetActive(false);
	return true;
}

void CMenus::RenderMapSpecsCard(CUIRect Rect, const char *pMapName)
{
	Rect.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.22f), IGraphics::CORNER_ALL, 5.0f);
	Rect.Margin(8.0f, &Rect);

	const CSavedMaps &SavedMaps = GameClient()->m_SavedMaps;
	const auto *pDetails = SavedMaps.GetMapDetails(pMapName);
	const auto *pPlayerStatus = SavedMaps.GetPlayerMapStatus(pMapName);

	CServerMapPreview::SMapCatalogInfo Catalog;
	const bool HasCatalog = m_ServerMapPreview.LookupCatalog(pMapName, Catalog);
	const bool HasDetails = pDetails && pDetails->m_Loaded;

	const std::string TypeStr = (HasDetails && !pDetails->m_Type.empty()) ? pDetails->m_Type : Catalog.m_Type;
	const int Difficulty = HasDetails ? pDetails->m_Difficulty : Catalog.m_Stars;
	const int Points = HasDetails ? pDetails->m_Points : Catalog.m_Points;
	const std::string MapperStr = (HasDetails && !pDetails->m_Mapper.empty()) ? pDetails->m_Mapper : Catalog.m_Mapper;

	const auto RenderPair = [this](CUIRect Cell, const char *pKey, const char *pVal, ColorRGBA ValColor = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), float KeyW = 62.0f) {
		CUIRect KeyRect, ValRect;
		Cell.VSplitLeft(std::min(KeyW, Cell.w * 0.48f), &KeyRect, &ValRect);
		TextRender()->TextColor(ColorRGBA(0.75f, 0.8f, 0.85f, 1.0f));
		Ui()->DoLabel(&KeyRect, pKey, 10.5f, TEXTALIGN_ML);
		TextRender()->TextColor(ValColor);
		SLabelProperties Props;
		Props.m_EllipsisAtEnd = true;
		Props.m_MaxWidth = ValRect.w;
		Ui()->DoLabel(&ValRect, pVal, 10.5f, TEXTALIGN_ML, Props);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	};

	const auto NextRow = [&](float H = 19.0f) {
		CUIRect Row;
		Rect.HSplitTop(std::min(H, Rect.h), &Row, &Rect);
		return Row;
	};

	if(HasDetails || HasCatalog)
	{
		char aStars[48], aPoints[32], aMedian[32], aFinishes[64];
		FormatStars(Difficulty, aStars, sizeof(aStars));
		if(Points >= 0)
			str_format(aPoints, sizeof(aPoints), "%d pts", Points);
		else
			str_copy(aPoints, "-", sizeof(aPoints));

		if(HasDetails)
		{
			FormatDuration(pDetails->m_MedianTime, aMedian, sizeof(aMedian));
			str_format(aFinishes, sizeof(aFinishes), "%d (%d jug.)", pDetails->m_Finishes, pDetails->m_Finishers);
		}
		else if(pDetails && pDetails->m_Loading)
		{
			str_copy(aMedian, "...", sizeof(aMedian));
			str_copy(aFinishes, "Cargando...", sizeof(aFinishes));
		}
		else
		{
			str_copy(aMedian, "-", sizeof(aMedian));
			str_copy(aFinishes, "-", sizeof(aFinishes));
		}

		CUIRect Row1 = NextRow();
		CUIRect C1, C2;
		Row1.VSplitMid(&C1, &C2, 8.0f);
		const ColorRGBA TypeCol = TypeStr.empty() ? ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f) : CServerMapPreview::GetCategoryColor(TypeStr.c_str());
		RenderPair(C1, "Tipo:", TypeStr.empty() ? "-" : TypeStr.c_str(), TypeCol, 42.0f);
		RenderPair(C2, "Estrellas:", aStars, ColorRGBA(1.0f, 0.85f, 0.25f, 1.0f), 64.0f);

		CUIRect Row2 = NextRow();
		Row2.VSplitMid(&C1, &C2, 8.0f);
		RenderPair(C1, "Puntos:", aPoints, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 50.0f);
		RenderPair(C2, "Media:", aMedian, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 48.0f);

		CUIRect Row3 = NextRow();
		Row3.VSplitMid(&C1, &C2, 8.0f);
		RenderPair(C1, "Mapper:", MapperStr.empty() ? "-" : MapperStr.c_str(), ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 50.0f);
		RenderPair(C2, "Finaliz.:", aFinishes, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), 54.0f);
	}
	else if(pDetails && pDetails->m_Loading)
	{
		RenderPair(NextRow(), "Estado:", "Cargando datos desde DDNet...", ColorRGBA(0.85f, 0.85f, 0.9f, 1.0f), 55.0f);
	}
	else
	{
		RenderPair(NextRow(), "Estado:", "No se encontraron datos en DDNet.", ColorRGBA(0.75f, 0.78f, 0.82f, 1.0f), 55.0f);
	}

	if(Rect.h >= 16.0f)
	{
		char aPlayerState[96];
		if(pPlayerStatus && pPlayerStatus->m_Finished)
		{
			char aBest[32];
			FormatDuration(pPlayerStatus->m_BestTime, aBest, sizeof(aBest));
			if(pPlayerStatus->m_Rank > 0)
				str_format(aPlayerState, sizeof(aPlayerState), "Finalizado (%s | #%d)", aBest, pPlayerStatus->m_Rank);
			else
				str_format(aPlayerState, sizeof(aPlayerState), "Finalizado (%s)", aBest);
			RenderPair(NextRow(), "Tu estado:", aPlayerState, ColorRGBA(0.3f, 0.95f, 0.4f, 1.0f), 66.0f);
		}
		else
		{
			RenderPair(NextRow(), "Tu estado:", SavedMaps.IsPlayerFinishesLoaded() ? "No finalizado" : "Cargando perfil...", ColorRGBA(0.95f, 0.55f, 0.35f, 1.0f), 66.0f);
		}
	}
}

void CMenus::RenderSavedMaps(CUIRect MainView)
{
	CSavedMaps &SavedMaps = GameClient()->m_SavedMaps;
	m_ServerMapPreview.TickCatalog();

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

	// --- Main Split: List (Left) & Preview + Details (Right) ---
	CUIRect ListPanel, DetailsPanel;
	MainView.VSplitLeft(MainView.w * 0.46f, &ListPanel, &DetailsPanel);
	DetailsPanel.VSplitLeft(8.0f, nullptr, &DetailsPanel);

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

	s_ListBox.DoStart(32.0f, static_cast<int>(vpFiltered.size()), 1, 3, SelectedIdx, &ListPanel);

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
		InfoRect.VSplitRight(4.0f, &InfoRect, nullptr);

		const auto *pPlayerStatus = SavedMaps.GetPlayerMapStatus(pEntry->m_Name.c_str());
		const bool Finished = pPlayerStatus && pPlayerStatus->m_Finished;

		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->TextColor(Finished ? ColorRGBA(0.25f, 0.9f, 0.35f, 1.0f) : ColorRGBA(0.6f, 0.6f, 0.6f, 0.6f));
		Ui()->DoLabel(&StatusIconRect, Finished ? FontIcon::FLAG_CHECKERED : FontIcon::MINUS, 11.0f, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);

		CUIRect TopLine, BottomLine;
		InfoRect.HSplitTop(14.0f, &TopLine, &BottomLine);

		// Render up to 2 compact tag pills on the right of TopLine
		for(size_t t = 0; t < pEntry->m_vTags.size() && t < 2; ++t)
		{
			const char *pTag = pEntry->m_vTags[t].c_str();
			const float PillW = std::min(74.0f, TextRender()->TextWidth(8.5f, pTag) + 10.0f);
			if(TopLine.w < PillW + 95.0f)
				break;
			CUIRect PillRect;
			TopLine.VSplitRight(PillW, &TopLine, &PillRect);
			TopLine.VSplitRight(3.0f, &TopLine, nullptr);
			PillRect.Draw(ColorRGBA(0.2f, 0.55f, 0.85f, 0.55f), IGraphics::CORNER_ALL, 3.0f);
			SLabelProperties TagProps;
			TagProps.m_EllipsisAtEnd = true;
			TagProps.m_MaxWidth = PillRect.w - 4.0f;
			Ui()->DoLabel(&PillRect, pTag, 8.5f, TEXTALIGN_MC, TagProps);
		}

		SLabelProperties NameProps;
		NameProps.m_EllipsisAtEnd = true;
		NameProps.m_MaxWidth = TopLine.w;
		Ui()->DoLabel(&TopLine, pEntry->m_Name.c_str(), 11.0f, TEXTALIGN_ML, NameProps);

		const auto *pDetails = SavedMaps.GetMapDetails(pEntry->m_Name.c_str());
		CServerMapPreview::SMapCatalogInfo Catalog;
		const bool HasCatalog = m_ServerMapPreview.LookupCatalog(pEntry->m_Name.c_str(), Catalog);
		char aSub[160];
		if(pDetails && pDetails->m_Loaded)
		{
			char aStars[32];
			FormatStars(pDetails->m_Difficulty, aStars, sizeof(aStars));
			str_format(aSub, sizeof(aSub), "%s | %s | %d pts", pDetails->m_Type.empty() ? "-" : pDetails->m_Type.c_str(), aStars, pDetails->m_Points);
		}
		else if(HasCatalog)
		{
			char aStars[32];
			FormatStars(Catalog.m_Stars, aStars, sizeof(aStars));
			if(Catalog.m_Points >= 0)
				str_format(aSub, sizeof(aSub), "%s | %s | %d pts", Catalog.m_Type.empty() ? "-" : Catalog.m_Type.c_str(), aStars, Catalog.m_Points);
			else
				str_format(aSub, sizeof(aSub), "%s | %s", Catalog.m_Type.empty() ? "-" : Catalog.m_Type.c_str(), aStars);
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
		SLabelProperties SubProps;
		SubProps.m_EllipsisAtEnd = true;
		SubProps.m_MaxWidth = BottomLine.w;
		Ui()->DoLabel(&BottomLine, aSub, 9.0f, TEXTALIGN_ML, SubProps);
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

	// Right Panel: Map Preview, Specs, Tags & Actions
	DetailsPanel.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 6.0f);
	DetailsPanel.Margin(10.0f, &DetailsPanel);

	if(s_SelectedMap.empty() || !SavedMaps.IsSaved(s_SelectedMap.c_str()))
	{
		m_ServerMapPreview.Clear();
		Ui()->DoLabel(&DetailsPanel, "Selecciona un mapa o agrega uno nuevo para ver su vista previa y datos.", 12.0f, TEXTALIGN_MC);
		return;
	}

	SavedMaps.RequestMapDetails(s_SelectedMap.c_str());
	m_ServerMapPreview.SetMapByName(s_SelectedMap.c_str());

	CUIRect HeaderRect, PreviewRect, SpecRect, TagsSectionRect, ActionsRect;
	DetailsPanel.HSplitTop(22.0f, &HeaderRect, &DetailsPanel);
	DetailsPanel.HSplitTop(6.0f, nullptr, &DetailsPanel);
	DetailsPanel.HSplitBottom(26.0f, &DetailsPanel, &ActionsRect);
	DetailsPanel.HSplitBottom(8.0f, &DetailsPanel, nullptr);

	// Header with map title + finished badge
	{
		const auto *pSelPlayerStatus = SavedMaps.GetPlayerMapStatus(s_SelectedMap.c_str());
		if(pSelPlayerStatus && pSelPlayerStatus->m_Finished)
		{
			CUIRect BadgeRect;
			HeaderRect.VSplitRight(82.0f, &HeaderRect, &BadgeRect);
			HeaderRect.VSplitRight(6.0f, &HeaderRect, nullptr);
			BadgeRect.Draw(ColorRGBA(0.2f, 0.65f, 0.3f, 0.65f), IGraphics::CORNER_ALL, 4.0f);
			Ui()->DoLabel(&BadgeRect, "Finalizado", 10.0f, TEXTALIGN_MC);
		}
		SLabelProperties HeaderProps;
		HeaderProps.m_EllipsisAtEnd = true;
		HeaderProps.m_MaxWidth = HeaderRect.w;
		Ui()->DoLabel(&HeaderRect, s_SelectedMap.c_str(), 15.0f, TEXTALIGN_ML, HeaderProps);
	}

	// Live Interactive Map Preview
	const float PreviewH = std::clamp(DetailsPanel.h * 0.42f, 100.0f, 185.0f);
	DetailsPanel.HSplitTop(PreviewH, &PreviewRect, &DetailsPanel);
	DetailsPanel.HSplitTop(8.0f, nullptr, &DetailsPanel);
	m_ServerMapPreview.Render(PreviewRect, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), false, true);

	// Compact Specifications Card (2 columns)
	const float SpecH = std::min(92.0f, std::max(52.0f, DetailsPanel.h * 0.48f));
	DetailsPanel.HSplitTop(SpecH, &SpecRect, &TagsSectionRect);
	RenderMapSpecsCard(SpecRect, s_SelectedMap.c_str());

	// Tags Assignment Section
	TagsSectionRect.HSplitTop(8.0f, nullptr, &TagsSectionRect);
	if(TagsSectionRect.h >= 38.0f)
	{
		CUIRect TagsTitle;
		TagsSectionRect.HSplitTop(16.0f, &TagsTitle, &TagsSectionRect);
		TagsSectionRect.HSplitTop(3.0f, nullptr, &TagsSectionRect);
		Ui()->DoLabel(&TagsTitle, "Etiquetas del mapa (clic para asignar/quitar):", 10.5f, TEXTALIGN_ML);

		static std::vector<CButtonContainer> s_vAssignTagBtns;
		const auto &vAllTags = SavedMaps.Tags();
		if(s_vAssignTagBtns.size() < vAllTags.size())
			s_vAssignTagBtns.resize(vAllTags.size());

		CUIRect TagRow;
		TagsSectionRect.HSplitTop(20.0f, &TagRow, &TagsSectionRect);
		for(size_t i = 0; i < vAllTags.size(); ++i)
		{
			const float BtnW = std::min(110.0f, std::max(54.0f, TextRender()->TextWidth(10.0f, vAllTags[i].c_str()) + 16.0f));
			if(TagRow.w < BtnW)
			{
				TagsSectionRect.HSplitTop(4.0f, nullptr, &TagsSectionRect);
				if(TagsSectionRect.h < 20.0f)
					break;
				TagsSectionRect.HSplitTop(20.0f, &TagRow, &TagsSectionRect);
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
	}

	// Bottom Actions: Vote Map (when in server) & Remove Map
	const bool IsOnline = Client()->State() == IClient::STATE_ONLINE;
	static CButtonContainer s_VoteMapButton;
	static CButtonContainer s_RemoveSelectedButton;
	if(IsOnline)
	{
		CUIRect VoteBtn, RemoveBtn;
		ActionsRect.VSplitMid(&VoteBtn, &RemoveBtn, 8.0f);

		const int VoteOptIdx = FindVoteOptionIndexForMap(s_SelectedMap.c_str());
		if(DoButton_Menu(&s_VoteMapButton, "Votar mapa", 0, &VoteBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.2f, 0.55f, 0.3f, 0.75f)))
		{
			VoteMapFromSaved(s_SelectedMap.c_str());
		}
		Ui()->DoToolTip(&s_VoteMapButton, &VoteBtn, VoteOptIdx >= 0 ? "Iniciar votación para cambiar a este mapa" : "Enviar /map al servidor para votar este mapa");

		if(DoButton_Menu(&s_RemoveSelectedButton, "Eliminar mapa", 0, &RemoveBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.65f, 0.2f, 0.2f, 0.65f)))
		{
			SavedMaps.RemoveMap(s_SelectedMap.c_str());
			s_SelectedMap.clear();
		}
	}
	else
	{
		CUIRect RemoveBtn;
		ActionsRect.VSplitRight(std::min(160.0f, ActionsRect.w), nullptr, &RemoveBtn);
		if(DoButton_Menu(&s_RemoveSelectedButton, "Eliminar mapa", 0, &RemoveBtn, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.65f, 0.2f, 0.2f, 0.65f)))
		{
			SavedMaps.RemoveMap(s_SelectedMap.c_str());
			s_SelectedMap.clear();
		}
	}
}
