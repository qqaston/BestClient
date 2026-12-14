/* Copyright © 2026 FClient / BestProject Team */
#include "notes.h"

#include <base/io.h>
#include <base/str.h>
#include <base/system.h>

#include <engine/console.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <algorithm>
#include <ctime>

namespace
{
std::string TrimTitle(const char *pStr)
{
	if(!pStr)
		return {};
	const char *pStart = pStr;
	while(*pStart && (*pStart == ' ' || *pStart == '\t' || *pStart == '\r' || *pStart == '\n'))
		++pStart;
	const char *pEnd = pStart + str_length(pStart);
	while(pEnd > pStart && (pEnd[-1] == ' ' || pEnd[-1] == '\t' || pEnd[-1] == '\r' || pEnd[-1] == '\n'))
		--pEnd;
	return std::string(pStart, pEnd);
}

void AppendEscapedQuoted(char *pBuf, size_t BufSize, const char *pStr)
{
	str_append(pBuf, "\"", BufSize);
	char *pDst = pBuf + str_length(pBuf);
	str_escape(&pDst, pStr, pBuf + BufSize - 2);
	str_append(pBuf, "\"", BufSize);
}
}

void CNotes::OnInit()
{
	Load();
}

void CNotes::OnConsoleInit()
{
	Console()->Register("add_note", "s[title] ?i[updated_at]", CFGFLAG_CLIENT, ConAddNote, this, "Add a note entry to notes.cfg");
	Console()->Register("note_line", "s[line]", CFGFLAG_CLIENT, ConNoteLine, this, "Append a text line to the last note");
	Console()->Register("remove_note", "s[title]", CFGFLAG_CLIENT, ConRemoveNote, this, "Remove a note by title");
	Console()->Register("clear_notes", "", CFGFLAG_CLIENT, ConClearNotes, this, "Remove all notes");
}

void CNotes::OnShutdown()
{
	Save();
}

void CNotes::ConAddNote(IConsole::IResult *pResult, void *pUserData)
{
	auto *pSelf = static_cast<CNotes *>(pUserData);
	const int64_t UpdatedAt = pResult->NumArguments() > 1 ? static_cast<int64_t>(pResult->GetInteger(1)) : 0;
	std::vector<std::string> vEmpty;
	pSelf->AddNote(pResult->GetString(0), vEmpty, UpdatedAt);
}

void CNotes::ConNoteLine(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CNotes *>(pUserData)->AppendLineToLastNote(pResult->GetString(0));
}

void CNotes::ConRemoveNote(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CNotes *>(pUserData)->RemoveNoteByTitle(pResult->GetString(0));
}

void CNotes::ConClearNotes(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CNotes *>(pUserData)->ClearNotes();
}

const CNotes::SNoteEntry *CNotes::FindById(int Id) const
{
	for(const auto &Note : m_vNotes)
	{
		if(Note.m_Id == Id)
			return &Note;
	}
	return nullptr;
}

int CNotes::AddNote(const char *pTitle, const std::vector<std::string> &vLines, int64_t UpdatedAt)
{
	std::string CleanTitle = TrimTitle(pTitle);
	if(CleanTitle.empty())
		CleanTitle = "Sin título";

	SNoteEntry Note;
	Note.m_Id = m_NextId++;
	Note.m_Title = std::move(CleanTitle);
	Note.m_vLines = vLines;
	if(!m_LoadingConfig && Note.m_vLines.empty())
		Note.m_vLines.emplace_back("");
	Note.m_UpdatedAt = UpdatedAt > 0 ? UpdatedAt : static_cast<int64_t>(std::time(nullptr));

	const int NewId = Note.m_Id;
	m_vNotes.push_back(std::move(Note));
	if(!m_LoadingConfig)
		Save();
	return NewId;
}

void CNotes::AppendLineToLastNote(const char *pLine)
{
	if(m_vNotes.empty())
	{
		std::vector<std::string> vEmpty;
		AddNote("Nota", vEmpty, 0);
	}
	m_vNotes.back().m_vLines.emplace_back(pLine ? pLine : "");
	if(!m_LoadingConfig)
		Save();
}

bool CNotes::UpdateNote(int Id, const char *pTitle, const std::vector<std::string> &vLines)
{
	for(auto &Note : m_vNotes)
	{
		if(Note.m_Id != Id)
			continue;

		std::string CleanTitle = TrimTitle(pTitle);
		if(CleanTitle.empty())
			CleanTitle = "Sin título";
		Note.m_Title = std::move(CleanTitle);
		Note.m_vLines = vLines;
		if(Note.m_vLines.empty())
			Note.m_vLines.emplace_back("");
		Note.m_UpdatedAt = static_cast<int64_t>(std::time(nullptr));
		if(!m_LoadingConfig)
			Save();
		return true;
	}
	return false;
}

bool CNotes::RemoveNoteById(int Id)
{
	const auto It = std::remove_if(m_vNotes.begin(), m_vNotes.end(), [Id](const SNoteEntry &Note) {
		return Note.m_Id == Id;
	});
	if(It == m_vNotes.end())
		return false;
	m_vNotes.erase(It, m_vNotes.end());
	if(!m_LoadingConfig)
		Save();
	return true;
}

bool CNotes::RemoveNoteByTitle(const char *pTitle)
{
	if(!pTitle || !pTitle[0])
		return false;
	for(auto It = m_vNotes.begin(); It != m_vNotes.end(); ++It)
	{
		if(str_comp_nocase(It->m_Title.c_str(), pTitle) == 0)
		{
			m_vNotes.erase(It);
			if(!m_LoadingConfig)
				Save();
			return true;
		}
	}
	return false;
}

void CNotes::ClearNotes()
{
	if(m_vNotes.empty())
		return;
	m_vNotes.clear();
	if(!m_LoadingConfig)
		Save();
}

std::string CNotes::GetFullText(int Id) const
{
	const SNoteEntry *pNote = FindById(Id);
	if(!pNote)
		return {};

	std::string Out;
	bool HasContent = false;
	for(size_t i = 0; i < pNote->m_vLines.size(); ++i)
	{
		if(i > 0)
			Out.push_back('\n');
		if(!pNote->m_vLines[i].empty())
			HasContent = true;
		Out += pNote->m_vLines[i];
	}
	return HasContent ? Out : pNote->m_Title;
}

void CNotes::Load()
{
	m_vNotes.clear();
	m_NextId = 1;

	if(Storage()->FileExists(CONFIG_FILENAME, IStorage::TYPE_ALL))
	{
		m_LoadingConfig = true;
		Console()->ExecuteFile(CONFIG_FILENAME, IConsole::CLIENT_ID_UNSPECIFIED, false, IStorage::TYPE_ALL);
		m_LoadingConfig = false;
		for(auto &Note : m_vNotes)
		{
			if(Note.m_vLines.empty())
				Note.m_vLines.emplace_back("");
		}
		return;
	}

	Save();
}

void CNotes::Save() const
{
	if(m_LoadingConfig)
		return;

	IOHANDLE File = Storage()->OpenFile(CONFIG_FILENAME, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return;

	const auto WriteLine = [&](const char *pLine) {
		io_write(File, pLine, str_length(pLine));
		io_write_newline(File);
	};

	WriteLine("# fClient Notes");

	for(const auto &Note : m_vNotes)
	{
		char aLine[IConsole::CMDLINE_LENGTH];
		str_copy(aLine, "add_note ");
		AppendEscapedQuoted(aLine, sizeof(aLine), Note.m_Title.c_str());
		if(Note.m_UpdatedAt > 0)
		{
			char aTs[32];
			str_format(aTs, sizeof(aTs), " %d", static_cast<int>(Note.m_UpdatedAt));
			str_append(aLine, aTs);
		}
		WriteLine(aLine);

		for(const auto &RawLine : Note.m_vLines)
		{
			size_t Offset = 0;
			do
			{
				size_t ChunkLen = std::min<size_t>(220, RawLine.size() - Offset);
				if(Offset + ChunkLen < RawLine.size())
				{
					while(ChunkLen > 0 && (static_cast<unsigned char>(RawLine[Offset + ChunkLen]) & 0xC0) == 0x80)
						--ChunkLen;
					if(ChunkLen == 0)
						ChunkLen = std::min<size_t>(220, RawLine.size() - Offset);
				}
				const std::string Chunk = RawLine.substr(Offset, ChunkLen);
				str_copy(aLine, "note_line ");
				AppendEscapedQuoted(aLine, sizeof(aLine), Chunk.c_str());
				WriteLine(aLine);
				Offset += ChunkLen;
			} while(Offset < RawLine.size());
		}

		io_write_newline(File);
	}

	io_close(File);
}
