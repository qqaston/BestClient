/* Copyright © 2026 FClient / BestProject Team */
#include "notes.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/input.h>
#include <engine/keys.h>
#include <engine/storage.h>
#include <engine/textrender.h>

#include <game/client/components/menus.h>
#include <game/client/gameclient.h>
#include <game/client/lineinput.h>
#include <game/client/ui.h>
#include <game/client/ui_listbox.h>
#include <game/client/ui_scrollregion.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

void CMenus::RenderNotes(CUIRect MainView)
{
	CNotes &Notes = GameClient()->m_Notes;

	MainView.Draw(ms_ColorTabbarActive, IGraphics::CORNER_B, 10.0f);
	MainView.Margin(10.0f, &MainView);

	static CLineInputBuffered<64> s_SearchInput;
	static CLineInputBuffered<64> s_TitleInput;
	static std::vector<std::unique_ptr<CLineInputBuffered<256>>> s_vpLineInputs;
	static int s_SelectedNoteId = -1;
	static int s_LoadedNoteId = -1;
	static bool s_Dirty = false;
	static float s_CopiedFeedbackUntil = -1.0f;
	static int s_PendingFocusLine = -1;
	static size_t s_PendingFocusCursor = 0;
	static CListBox s_ListBox;
	static CScrollRegion s_EditorScroll;

	const auto LoadNoteIntoEditor = [&](const CNotes::SNoteEntry &Note) {
		s_LoadedNoteId = Note.m_Id;
		s_TitleInput.Set(Note.m_Title.c_str());
		s_vpLineInputs.clear();
		if(Note.m_vLines.empty())
		{
			s_vpLineInputs.push_back(std::make_unique<CLineInputBuffered<256>>());
		}
		else
		{
			for(const auto &Line : Note.m_vLines)
			{
				auto pInput = std::make_unique<CLineInputBuffered<256>>();
				pInput->Set(Line.c_str());
				s_vpLineInputs.push_back(std::move(pInput));
			}
		}
		s_Dirty = false;
		s_PendingFocusLine = -1;
	};

	const auto SaveEditorToNote = [&]() {
		if(s_LoadedNoteId < 0 || !s_Dirty)
			return;
		std::vector<std::string> vLines;
		vLines.reserve(s_vpLineInputs.size());
		for(const auto &pInput : s_vpLineInputs)
			vLines.emplace_back(pInput->GetString());
		const char *pTitle = s_TitleInput.GetString()[0] != '\0' ? s_TitleInput.GetString() : "Sin título";
		Notes.UpdateNote(s_LoadedNoteId, pTitle, vLines);
		s_Dirty = false;
	};

	const auto CopyCurrentNote = [&]() {
		SaveEditorToNote();
		std::string FullText;
		bool HasContent = false;
		for(size_t i = 0; i < s_vpLineInputs.size(); ++i)
		{
			if(i > 0)
				FullText.push_back('\n');
			const char *pStr = s_vpLineInputs[i]->GetString();
			if(pStr[0] != '\0')
				HasContent = true;
			FullText += pStr;
		}
		if(!HasContent)
			FullText = s_TitleInput.GetString();
		Input()->SetClipboardText(FullText.c_str());
		s_CopiedFeedbackUntil = Client()->GlobalTime() + 1.5f;
	};

	// --- Top Controls Bar ---
	CUIRect TopBar;
	MainView.HSplitTop(24.0f, &TopBar, &MainView);
	MainView.HSplitTop(8.0f, nullptr, &MainView);

	CUIRect SearchRect, NewNoteBtnRect, OpenCfgBtnRect;
	TopBar.VSplitLeft(220.0f, &SearchRect, &TopBar);
	TopBar.VSplitRight(120.0f, &TopBar, &NewNoteBtnRect);
	TopBar.VSplitRight(6.0f, &TopBar, nullptr);
	TopBar.VSplitRight(115.0f, &TopBar, &OpenCfgBtnRect);

	s_SearchInput.SetEmptyText("Buscar nota...");
	Ui()->DoEditBox(&s_SearchInput, &SearchRect, 11.5f);

	static CButtonContainer s_OpenCfgButton;
	if(DoButton_Menu(&s_OpenCfgButton, "Abrir notes.cfg", 0, &OpenCfgBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f))
	{
		SaveEditorToNote();
		char aBuf[IO_MAX_PATH_LENGTH];
		Storage()->GetCompletePath(IStorage::TYPE_SAVE, CNotes::CONFIG_FILENAME, aBuf, sizeof(aBuf));
		Client()->ViewFile(aBuf);
	}

	static CButtonContainer s_NewNoteButton;
	if(DoButton_Menu(&s_NewNoteButton, "+ Nueva nota", 0, &NewNoteBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f, ColorRGBA(0.2f, 0.55f, 0.25f, 0.75f)))
	{
		SaveEditorToNote();
		char aTitle[64];
		str_format(aTitle, sizeof(aTitle), "Nota %d", static_cast<int>(Notes.Notes().size()) + 1);
		const int NewId = Notes.AddNote(aTitle, {""});
		s_SelectedNoteId = NewId;
		if(const auto *pNote = Notes.FindById(NewId))
			LoadNoteIntoEditor(*pNote);
		Ui()->SetActiveItem(&s_TitleInput);
		s_TitleInput.SelectAll();
	}

	// --- Filter Notes ---
	std::vector<const CNotes::SNoteEntry *> vpFiltered;
	const char *pSearch = s_SearchInput.GetString();
	for(const auto &Note : Notes.Notes())
	{
		if(pSearch[0] != '\0')
		{
			bool Match = str_utf8_find_nocase(Note.m_Title.c_str(), pSearch) != nullptr;
			if(!Match)
			{
				for(const auto &Line : Note.m_vLines)
				{
					if(str_utf8_find_nocase(Line.c_str(), pSearch) != nullptr)
					{
						Match = true;
						break;
					}
				}
			}
			if(!Match)
				continue;
		}
		vpFiltered.push_back(&Note);
	}

	// --- Main Split: Notes List (Left) & Editor (Right) ---
	CUIRect ListPanel, EditorPanel;
	MainView.VSplitLeft(MainView.w * 0.36f, &ListPanel, &EditorPanel);
	EditorPanel.VSplitLeft(8.0f, nullptr, &EditorPanel);

	int SelectedIdx = -1;
	for(size_t i = 0; i < vpFiltered.size(); ++i)
	{
		if(vpFiltered[i]->m_Id == s_SelectedNoteId)
		{
			SelectedIdx = static_cast<int>(i);
			break;
		}
	}
	if(SelectedIdx == -1 && !vpFiltered.empty())
	{
		SelectedIdx = 0;
		s_SelectedNoteId = vpFiltered[0]->m_Id;
	}

	s_ListBox.DoStart(36.0f, static_cast<int>(vpFiltered.size()), 1, 3, SelectedIdx, &ListPanel);

	int NoteIdToDelete = -1;
	bool ClickedRowAction = false;
	static std::vector<CButtonContainer> s_vRowCopyBtns;
	static std::vector<CButtonContainer> s_vRowDelBtns;
	if(s_vRowCopyBtns.size() < vpFiltered.size())
		s_vRowCopyBtns.resize(vpFiltered.size());
	if(s_vRowDelBtns.size() < vpFiltered.size())
		s_vRowDelBtns.resize(vpFiltered.size());

	for(size_t i = 0; i < vpFiltered.size(); ++i)
	{
		const auto *pNote = vpFiltered[i];
		const CListboxItem Item = s_ListBox.DoNextItem(pNote, SelectedIdx == static_cast<int>(i));
		if(!Item.m_Visible)
			continue;

		CUIRect Row = Item.m_Rect;
		Row.Margin(4.0f, &Row);

		CUIRect DelBtnRect, CopyBtnRect, InfoRect;
		Row.VSplitRight(22.0f, &InfoRect, &DelBtnRect);
		InfoRect.VSplitRight(3.0f, &InfoRect, nullptr);
		InfoRect.VSplitRight(22.0f, &InfoRect, &CopyBtnRect);
		InfoRect.VSplitRight(4.0f, &InfoRect, nullptr);

		CUIRect TopLine, BottomLine;
		InfoRect.HSplitTop(15.0f, &TopLine, &BottomLine);

		SLabelProperties TitleProps;
		TitleProps.m_EllipsisAtEnd = true;
		TitleProps.m_MaxWidth = TopLine.w;
		Ui()->DoLabel(&TopLine, pNote->m_Title.c_str(), 11.5f, TEXTALIGN_ML, TitleProps);

		const char *pPreview = "(Vacía)";
		for(const auto &Line : pNote->m_vLines)
		{
			if(!Line.empty())
			{
				pPreview = Line.c_str();
				break;
			}
		}
		TextRender()->TextColor(ColorRGBA(0.75f, 0.8f, 0.85f, 0.85f));
		SLabelProperties SubProps;
		SubProps.m_EllipsisAtEnd = true;
		SubProps.m_MaxWidth = BottomLine.w;
		Ui()->DoLabel(&BottomLine, pPreview, 9.5f, TEXTALIGN_ML, SubProps);
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		CopyBtnRect.HMargin(3.0f, &CopyBtnRect);
		DelBtnRect.HMargin(3.0f, &DelBtnRect);

		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		if(DoButton_Menu(&s_vRowCopyBtns[i], FontIcon::COPY, 0, &CopyBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 3.0f, 0.0f, ColorRGBA(0.2f, 0.45f, 0.75f, 0.5f)))
		{
			if(pNote->m_Id == s_LoadedNoteId && s_Dirty)
				SaveEditorToNote();
			Input()->SetClipboardText(Notes.GetFullText(pNote->m_Id).c_str());
			s_CopiedFeedbackUntil = Client()->GlobalTime() + 1.5f;
			ClickedRowAction = true;
		}
		if(DoButton_Menu(&s_vRowDelBtns[i], FontIcon::TRASH, 0, &DelBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 3.0f, 0.0f, ColorRGBA(0.6f, 0.2f, 0.2f, 0.5f)))
		{
			NoteIdToDelete = pNote->m_Id;
			ClickedRowAction = true;
		}
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		Ui()->DoToolTip(&s_vRowCopyBtns[i], &CopyBtnRect, "Copiar nota");
		Ui()->DoToolTip(&s_vRowDelBtns[i], &DelBtnRect, "Borrar nota");
	}

	const int NewSelected = s_ListBox.DoEnd();
	if(!ClickedRowAction && NewSelected >= 0 && NewSelected < static_cast<int>(vpFiltered.size()))
	{
		const int NewId = vpFiltered[NewSelected]->m_Id;
		if(NewId != s_SelectedNoteId)
		{
			SaveEditorToNote();
			s_SelectedNoteId = NewId;
		}
	}

	if(NoteIdToDelete >= 0)
	{
		if(NoteIdToDelete == s_LoadedNoteId)
		{
			s_LoadedNoteId = -1;
			s_Dirty = false;
			s_vpLineInputs.clear();
		}
		if(NoteIdToDelete == s_SelectedNoteId)
			s_SelectedNoteId = -1;
		Notes.RemoveNoteById(NoteIdToDelete);
		return;
	}

	// Sync loaded note in editor with selected note
	const CNotes::SNoteEntry *pSelectedNote = Notes.FindById(s_SelectedNoteId);
	if(pSelectedNote && s_LoadedNoteId != pSelectedNote->m_Id)
		LoadNoteIntoEditor(*pSelectedNote);

	// --- Right Panel: Note Editor ---
	EditorPanel.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 6.0f);
	EditorPanel.Margin(10.0f, &EditorPanel);

	if(!pSelectedNote)
	{
		s_LoadedNoteId = -1;
		s_Dirty = false;
		s_vpLineInputs.clear();
		Ui()->DoLabel(&EditorPanel, "No hay notas seleccionadas. Pulsa '+ Nueva nota' para crear una.", 12.0f, TEXTALIGN_MC);
		return;
	}

	// Ctrl+S shortcut to save current note
	if(s_Dirty && Input()->ModifierIsPressed() && Input()->KeyPress(KEY_S))
		SaveEditorToNote();

	CUIRect TitleRow, TitleLabelRect, TitleInputRect, ActionsRect, EditorBoxRect;
	EditorPanel.HSplitTop(24.0f, &TitleRow, &EditorPanel);
	EditorPanel.HSplitTop(8.0f, nullptr, &EditorPanel);
	EditorPanel.HSplitBottom(26.0f, &EditorBoxRect, &ActionsRect);
	EditorBoxRect.HSplitBottom(8.0f, &EditorBoxRect, nullptr);

	TitleRow.VSplitLeft(48.0f, &TitleLabelRect, &TitleInputRect);
	Ui()->DoLabel(&TitleLabelRect, "Título:", 12.0f, TEXTALIGN_ML);
	s_TitleInput.SetEmptyText("Título de la nota...");
	if(Ui()->DoEditBox(&s_TitleInput, &TitleInputRect, 12.0f))
		s_Dirty = true;

	// Multi-line Editor Frame + Scrollable Lines
	EditorBoxRect.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.20f), IGraphics::CORNER_ALL, 5.0f);
	EditorBoxRect.Margin(6.0f, &EditorBoxRect);

	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = 24.0f * 2.0f;
	s_EditorScroll.Begin(&EditorBoxRect, &ScrollParams);

	int InsertAfterIdx = -1;
	std::string SplitRemainder;
	int RemoveLineIdx = -1;
	int FocusLineAfter = -1;
	size_t FocusCursorAfter = 0;

	static std::vector<CButtonContainer> s_vDelLineBtns;
	if(s_vDelLineBtns.size() < s_vpLineInputs.size())
		s_vDelLineBtns.resize(s_vpLineInputs.size());

	for(size_t i = 0; i < s_vpLineInputs.size(); ++i)
	{
		CUIRect Row;
		EditorBoxRect.HSplitTop(22.0f, &Row, &EditorBoxRect);
		EditorBoxRect.HSplitTop(2.0f, nullptr, &EditorBoxRect);

		const bool WantScroll = s_PendingFocusLine == static_cast<int>(i);
		if(!s_EditorScroll.AddRect(Row, WantScroll))
			continue;

		if(WantScroll)
		{
			Ui()->SetActiveItem(s_vpLineInputs[i].get());
			const size_t ClampedOffset = std::min(s_PendingFocusCursor, s_vpLineInputs[i]->GetLength());
			s_vpLineInputs[i]->SetCursorOffset(ClampedOffset);
			s_vpLineInputs[i]->SelectNothing();
			s_PendingFocusLine = -1;
		}

		CUIRect NumRect, LineInputRect, LineDelRect;
		Row.VSplitLeft(24.0f, &NumRect, &LineInputRect);
		LineInputRect.VSplitLeft(4.0f, nullptr, &LineInputRect);

		char aLineNum[16];
		str_format(aLineNum, sizeof(aLineNum), "%d", static_cast<int>(i + 1));
		TextRender()->TextColor(ColorRGBA(0.6f, 0.65f, 0.72f, 0.75f));
		Ui()->DoLabel(&NumRect, aLineNum, 10.0f, TEXTALIGN_MR);
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		if(s_vpLineInputs.size() > 1)
		{
			LineInputRect.VSplitRight(20.0f, &LineInputRect, &LineDelRect);
			LineInputRect.VSplitRight(4.0f, &LineInputRect, nullptr);
			LineDelRect.HMargin(2.0f, &LineDelRect);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			if(DoButton_Menu(&s_vDelLineBtns[i], FontIcon::XMARK, 0, &LineDelRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 3.0f, 0.0f, ColorRGBA(0.55f, 0.2f, 0.2f, 0.35f)))
				RemoveLineIdx = static_cast<int>(i);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		}

		const bool ActiveBefore = s_vpLineInputs[i]->IsActive();
		const bool WasEmpty = s_vpLineInputs[i]->IsEmpty();
		s_vpLineInputs[i]->SetEmptyText(i == 0 ? "Escribe tu nota aquí..." : "");
		if(Ui()->DoEditBox(s_vpLineInputs[i].get(), &LineInputRect, 11.5f))
			s_Dirty = true;

		if(ActiveBefore)
		{
			if(Input()->KeyPress(KEY_RETURN) || Input()->KeyPress(KEY_KP_ENTER))
			{
				const size_t Cursor = std::min(s_vpLineInputs[i]->GetCursorOffset(), s_vpLineInputs[i]->GetLength());
				const std::string CurText = s_vpLineInputs[i]->GetString();
				const std::string Before = CurText.substr(0, Cursor);
				SplitRemainder = CurText.substr(Cursor);
				s_vpLineInputs[i]->Set(Before.c_str());
				InsertAfterIdx = static_cast<int>(i);
				s_Dirty = true;
			}
			else if(WasEmpty && s_vpLineInputs.size() > 1 && Input()->KeyPress(KEY_BACKSPACE))
			{
				RemoveLineIdx = static_cast<int>(i);
				if(i > 0)
				{
					FocusLineAfter = static_cast<int>(i - 1);
					FocusCursorAfter = s_vpLineInputs[i - 1]->GetLength();
				}
				else
				{
					FocusLineAfter = 0;
					FocusCursorAfter = 0;
				}
				s_Dirty = true;
			}
			else if(Input()->KeyPress(KEY_UP) && i > 0)
			{
				FocusLineAfter = static_cast<int>(i - 1);
				FocusCursorAfter = s_vpLineInputs[i]->GetCursorOffset();
			}
			else if(Input()->KeyPress(KEY_DOWN) && i + 1 < s_vpLineInputs.size())
			{
				FocusLineAfter = static_cast<int>(i + 1);
				FocusCursorAfter = s_vpLineInputs[i]->GetCursorOffset();
			}
		}
	}

	s_EditorScroll.End();

	if(InsertAfterIdx >= 0 && InsertAfterIdx < static_cast<int>(s_vpLineInputs.size()))
	{
		auto pNewLine = std::make_unique<CLineInputBuffered<256>>();
		pNewLine->Set(SplitRemainder.c_str());
		s_vpLineInputs.insert(s_vpLineInputs.begin() + InsertAfterIdx + 1, std::move(pNewLine));
		s_PendingFocusLine = InsertAfterIdx + 1;
		s_PendingFocusCursor = 0;
	}
	else if(RemoveLineIdx >= 0 && RemoveLineIdx < static_cast<int>(s_vpLineInputs.size()) && s_vpLineInputs.size() > 1)
	{
		s_vpLineInputs.erase(s_vpLineInputs.begin() + RemoveLineIdx);
		s_Dirty = true;
		if(FocusLineAfter >= 0)
		{
			s_PendingFocusLine = std::clamp(FocusLineAfter, 0, static_cast<int>(s_vpLineInputs.size()) - 1);
			s_PendingFocusCursor = FocusCursorAfter;
		}
	}
	else if(FocusLineAfter >= 0)
	{
		s_PendingFocusLine = std::clamp(FocusLineAfter, 0, static_cast<int>(s_vpLineInputs.size()) - 1);
		s_PendingFocusCursor = FocusCursorAfter;
	}

	// --- Bottom Action Bar ---
	CUIRect AddLineBtnRect, DeleteBtnRect, CopyBtnRect, SaveBtnRect;
	ActionsRect.VSplitLeft(86.0f, &AddLineBtnRect, &ActionsRect);
	ActionsRect.VSplitRight(86.0f, &ActionsRect, &DeleteBtnRect);
	ActionsRect.VSplitRight(6.0f, &ActionsRect, nullptr);
	ActionsRect.VSplitRight(105.0f, &ActionsRect, &CopyBtnRect);
	ActionsRect.VSplitRight(6.0f, &ActionsRect, nullptr);
	ActionsRect.VSplitRight(105.0f, &ActionsRect, &SaveBtnRect);

	static CButtonContainer s_AddLineBtn;
	if(DoButton_Menu(&s_AddLineBtn, "+ Línea", 0, &AddLineBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f))
	{
		s_vpLineInputs.push_back(std::make_unique<CLineInputBuffered<256>>());
		s_PendingFocusLine = static_cast<int>(s_vpLineInputs.size()) - 1;
		s_PendingFocusCursor = 0;
		s_Dirty = true;
	}

	static CButtonContainer s_SaveNoteBtn;
	const char *pSaveLabel = s_Dirty ? "Guardar *" : "Guardado";
	const ColorRGBA SaveCol = s_Dirty ? ColorRGBA(0.2f, 0.65f, 0.3f, 0.85f) : ColorRGBA(0.25f, 0.45f, 0.3f, 0.45f);
	if(DoButton_Menu(&s_SaveNoteBtn, pSaveLabel, 0, &SaveBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, SaveCol))
	{
		SaveEditorToNote();
	}

	const bool RecentlyCopied = Client()->GlobalTime() < s_CopiedFeedbackUntil;
	static CButtonContainer s_CopyNoteBtn;
	const char *pCopyLabel = RecentlyCopied ? "¡Copiado!" : "Copiar";
	const ColorRGBA CopyCol = RecentlyCopied ? ColorRGBA(0.2f, 0.65f, 0.4f, 0.8f) : ColorRGBA(0.2f, 0.45f, 0.75f, 0.7f);
	if(DoButton_Menu(&s_CopyNoteBtn, pCopyLabel, 0, &CopyBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, CopyCol))
	{
		CopyCurrentNote();
	}

	static CButtonContainer s_DeleteNoteBtn;
	if(DoButton_Menu(&s_DeleteNoteBtn, "Borrar", 0, &DeleteBtnRect, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.65f, 0.2f, 0.2f, 0.7f)))
	{
		const int DeleteId = s_SelectedNoteId;
		s_LoadedNoteId = -1;
		s_SelectedNoteId = -1;
		s_Dirty = false;
		s_vpLineInputs.clear();
		Notes.RemoveNoteById(DeleteId);
	}
}
