/* Copyright © 2026 BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_SAVED_MAPS_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_SAVED_MAPS_H

#include <engine/console.h>

#include <game/client/component.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class IHttpRequest;

class CSavedMaps : public CComponent
{
public:
	struct SSavedMapEntry
	{
		std::string m_Name;
		std::vector<std::string> m_vTags;
		int64_t m_AddedAt = 0;
	};

	struct SMapDetails
	{
		bool m_Loaded = false;
		bool m_Loading = false;
		bool m_Failed = false;
		std::string m_Type;
		int m_Difficulty = 0;
		int m_Points = 0;
		double m_MedianTime = 0.0;
		int m_Finishes = 0;
		int m_Finishers = 0;
		std::string m_Mapper;
		std::string m_Release;
	};

	struct SPlayerMapStatus
	{
		bool m_Finished = false;
		double m_BestTime = 0.0;
		int m_Rank = 0;
	};

	int Sizeof() const override { return sizeof(*this); }

	void OnInit() override;
	void OnConsoleInit() override;
	void OnReset() override;
	void OnUpdate() override;
	void OnShutdown() override;

	bool IsSaved(const char *pMapName) const;
	bool ToggleSaveMap(const char *pMapName);
	bool AddMap(const char *pMapName, int64_t AddedAt = 0);
	bool RemoveMap(const char *pMapName);

	const std::vector<SSavedMapEntry> &Entries() const { return m_vEntries; }
	const std::vector<std::string> &Tags() const { return m_vTags; }
	const SSavedMapEntry *GetEntry(const char *pMapName) const;

	bool HasTag(const char *pMapName, const char *pTag) const;
	bool SetMapTag(const char *pMapName, const char *pTag, bool Enabled);
	bool ToggleMapTag(const char *pMapName, const char *pTag);
	bool AddGlobalTag(const char *pTag);
	bool RenameGlobalTag(const char *pOldTag, const char *pNewTag);
	bool DeleteGlobalTag(const char *pTag);

	void RequestMapDetails(const char *pMapName, bool Force = false);
	const SMapDetails *GetMapDetails(const char *pMapName) const;
	const SPlayerMapStatus *GetPlayerMapStatus(const char *pMapName) const;
	void RefreshPlayerFinishes(bool Force = false);
	bool IsPlayerFinishesLoaded() const { return m_PlayerFinishesLoaded; }

private:
	enum
	{
		PLAYER_NAME_LENGTH = 64,
		RETRY_DELAY_SECONDS = 30,
	};

	std::vector<SSavedMapEntry> m_vEntries;
	std::vector<std::string> m_vTags;
	std::unordered_map<std::string, SMapDetails> m_MapDetails;
	std::unordered_map<std::string, std::shared_ptr<IHttpRequest>> m_MapTasks;

	std::unordered_map<std::string, SPlayerMapStatus> m_PlayerFinishes;
	std::shared_ptr<IHttpRequest> m_pPlayerTask;
	char m_aPlayerName[PLAYER_NAME_LENGTH] = "";
	char m_aLoadedPlayerName[PLAYER_NAME_LENGTH] = "";
	int64_t m_NextPlayerRetry = 0;
	bool m_PlayerFinishesLoaded = false;
	bool m_LoadingConfig = false;

	void Load();
	bool LoadLegacyJson();
	void Save() const;
	void ProcessMapTasks();
	void ProcessPlayerTask();
	void StartPlayerTask();
	void ResetPlayerTask();

	static void ConQuickSaveMap(IConsole::IResult *pResult, void *pUserData);
	static void ConAddSavedTag(IConsole::IResult *pResult, void *pUserData);
	static void ConRemoveSavedTag(IConsole::IResult *pResult, void *pUserData);
	static void ConRenameSavedTag(IConsole::IResult *pResult, void *pUserData);
	static void ConAddSavedMap(IConsole::IResult *pResult, void *pUserData);
	static void ConRemoveSavedMap(IConsole::IResult *pResult, void *pUserData);
	static void ConTagSavedMap(IConsole::IResult *pResult, void *pUserData);
	static void ConUntagSavedMap(IConsole::IResult *pResult, void *pUserData);
};

#endif
