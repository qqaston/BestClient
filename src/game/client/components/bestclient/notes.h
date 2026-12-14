/* Copyright © 2026 FClient / BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_NOTES_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_NOTES_H

#include <engine/console.h>

#include <game/client/component.h>

#include <cstdint>
#include <string>
#include <vector>

class CNotes : public CComponent
{
public:
	struct SNoteEntry
	{
		int m_Id = 0;
		std::string m_Title;
		std::vector<std::string> m_vLines;
		int64_t m_UpdatedAt = 0;
	};

	static constexpr const char *CONFIG_FILENAME = "notes.cfg";

	int Sizeof() const override { return sizeof(*this); }

	void OnInit() override;
	void OnConsoleInit() override;
	void OnShutdown() override;

	const std::vector<SNoteEntry> &Notes() const { return m_vNotes; }
	const SNoteEntry *FindById(int Id) const;

	int AddNote(const char *pTitle, const std::vector<std::string> &vLines = {""}, int64_t UpdatedAt = 0);
	bool UpdateNote(int Id, const char *pTitle, const std::vector<std::string> &vLines);
	bool RemoveNoteById(int Id);
	bool RemoveNoteByTitle(const char *pTitle);
	void ClearNotes();
	std::string GetFullText(int Id) const;

private:
	std::vector<SNoteEntry> m_vNotes;
	int m_NextId = 1;
	bool m_LoadingConfig = false;

	void Load();
	void Save() const;
	void AppendLineToLastNote(const char *pLine);

	static void ConAddNote(IConsole::IResult *pResult, void *pUserData);
	static void ConNoteLine(IConsole::IResult *pResult, void *pUserData);
	static void ConRemoveNote(IConsole::IResult *pResult, void *pUserData);
	static void ConClearNotes(IConsole::IResult *pResult, void *pUserData);
};

#endif
