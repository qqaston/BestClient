/* Copyright © 2026 BestProject Team */
#include "saved_maps.h"

#include <base/io.h>
#include <base/str.h>
#include <base/system.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/console.h>
#include <engine/http.h>
#include <engine/serverbrowser.h>
#include <engine/shared/json.h>
#include <engine/storage.h>

#include <game/client/components/chat.h>
#include <game/client/gameclient.h>

#include <algorithm>
#include <ctime>

namespace
{
constexpr const char *SAVED_MAPS_CFG_FILENAME = "saved_maps.cfg";
constexpr const char *LEGACY_SAVED_MAPS_JSON_FILENAME = "saved_maps.json";

std::string NormalizeMapKey(const char *pMapName)
{
	if(!pMapName || !pMapName[0])
		return {};
	char aLower[MAX_MAP_LENGTH];
	str_utf8_tolower(pMapName, aLower, sizeof(aLower));
	return std::string(aLower);
}

void AppendEscapedQuoted(char *pBuf, size_t BufSize, const char *pStr)
{
	str_append(pBuf, "\"", BufSize);
	char *pDst = pBuf + str_length(pBuf);
	str_escape(&pDst, pStr, pBuf + BufSize - 2);
	str_append(pBuf, "\"", BufSize);
}

std::string TrimString(const char *pStr)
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

bool EqualsNoCase(const std::string &A, const char *pB)
{
	return pB && str_comp_nocase(A.c_str(), pB) == 0;
}

double JsonToDouble(const json_value *pVal)
{
	if(!pVal || pVal == &json_value_none)
		return 0.0;
	if(pVal->type == json_double)
		return pVal->u.dbl;
	if(pVal->type == json_integer)
		return static_cast<double>(pVal->u.integer);
	return 0.0;
}

int JsonToInt(const json_value *pVal)
{
	if(!pVal || pVal == &json_value_none)
		return 0;
	if(pVal->type == json_integer)
		return static_cast<int>(pVal->u.integer);
	if(pVal->type == json_double)
		return static_cast<int>(pVal->u.dbl);
	return 0;
}

bool ParseMapDetailsJson(const json_value *pRoot, CSavedMaps::SMapDetails &Details)
{
	if(!pRoot || pRoot == &json_value_none || pRoot->type != json_object)
		return false;

	const json_value *pName = json_object_get(pRoot, "name");
	if(!pName || pName == &json_value_none || pName->type != json_string || pName->u.string.ptr[0] == '\0')
		return false;

	const json_value *pType = json_object_get(pRoot, "type");
	if(pType && pType != &json_value_none && pType->type == json_string)
		Details.m_Type = pType->u.string.ptr;

	Details.m_Difficulty = JsonToInt(json_object_get(pRoot, "difficulty"));
	Details.m_Points = JsonToInt(json_object_get(pRoot, "points"));
	Details.m_MedianTime = JsonToDouble(json_object_get(pRoot, "median_time"));
	Details.m_Finishes = JsonToInt(json_object_get(pRoot, "finishes"));
	Details.m_Finishers = JsonToInt(json_object_get(pRoot, "finishers"));

	const json_value *pMapper = json_object_get(pRoot, "mapper");
	if(pMapper && pMapper != &json_value_none && pMapper->type == json_string)
		Details.m_Mapper = pMapper->u.string.ptr;

	const json_value *pRelease = json_object_get(pRoot, "release");
	if(pRelease && pRelease != &json_value_none && pRelease->type == json_string)
		Details.m_Release = pRelease->u.string.ptr;

	Details.m_Loaded = true;
	Details.m_Loading = false;
	Details.m_Failed = false;
	return true;
}

bool ParsePlayerFinishesJson(const json_value *pRoot, std::unordered_map<std::string, CSavedMaps::SPlayerMapStatus> &OutFinishes)
{
	if(!pRoot || pRoot == &json_value_none || pRoot->type != json_object)
		return false;

	const json_value *pTypes = json_object_get(pRoot, "types");
	if(!pTypes || pTypes == &json_value_none || pTypes->type != json_object)
		return false;

	for(unsigned TypeIdx = 0; TypeIdx < pTypes->u.object.length; ++TypeIdx)
	{
		const json_value *pTypeObj = pTypes->u.object.values[TypeIdx].value;
		if(!pTypeObj || pTypeObj->type != json_object)
			continue;

		const json_value *pMaps = json_object_get(pTypeObj, "maps");
		if(!pMaps || pMaps == &json_value_none || pMaps->type != json_object)
			continue;

		for(unsigned MapIdx = 0; MapIdx < pMaps->u.object.length; ++MapIdx)
		{
			const char *pMapName = pMaps->u.object.values[MapIdx].name;
			const json_value *pMapObj = pMaps->u.object.values[MapIdx].value;
			if(!pMapName || !pMapName[0] || !pMapObj || pMapObj->type != json_object)
				continue;

			const int Finishes = JsonToInt(json_object_get(pMapObj, "finishes"));
			if(Finishes <= 0)
				continue;

			CSavedMaps::SPlayerMapStatus Status;
			Status.m_Finished = true;
			Status.m_BestTime = JsonToDouble(json_object_get(pMapObj, "time"));
			Status.m_Rank = JsonToInt(json_object_get(pMapObj, "rank"));
			OutFinishes[NormalizeMapKey(pMapName)] = Status;
		}
	}

	return true;
}
}

void CSavedMaps::OnInit()
{
	Load();
}

void CSavedMaps::OnConsoleInit()
{
	Console()->Register("bc_quick_save_map", "", CFGFLAG_CLIENT, ConQuickSaveMap, this, "Quick-save or unsave the current map");
	Console()->Register("add_saved_tag", "s[tag]", CFGFLAG_CLIENT, ConAddSavedTag, this, "Add a saved maps tag");
	Console()->Register("remove_saved_tag", "s[tag]", CFGFLAG_CLIENT, ConRemoveSavedTag, this, "Remove a saved maps tag");
	Console()->Register("rename_saved_tag", "s[old_tag] s[new_tag]", CFGFLAG_CLIENT, ConRenameSavedTag, this, "Rename a saved maps tag");
	Console()->Register("add_saved_map", "s[map] ?i[added_at]", CFGFLAG_CLIENT, ConAddSavedMap, this, "Add a map to Saved Maps");
	Console()->Register("remove_saved_map", "s[map]", CFGFLAG_CLIENT, ConRemoveSavedMap, this, "Remove a map from Saved Maps");
	Console()->Register("tag_saved_map", "s[map] s[tag]", CFGFLAG_CLIENT, ConTagSavedMap, this, "Assign a tag to a saved map");
	Console()->Register("untag_saved_map", "s[map] s[tag]", CFGFLAG_CLIENT, ConUntagSavedMap, this, "Remove a tag from a saved map");
}

void CSavedMaps::OnReset()
{
	for(auto &[Name, pTask] : m_MapTasks)
	{
		if(pTask)
			pTask->Abort();
	}
	m_MapTasks.clear();
	ResetPlayerTask();
}

void CSavedMaps::OnShutdown()
{
	OnReset();
	Save();
}

void CSavedMaps::ConQuickSaveMap(IConsole::IResult *pResult, void *pUserData)
{
	auto *pSelf = static_cast<CSavedMaps *>(pUserData);
	if(pSelf->Client()->State() != IClient::STATE_ONLINE)
		return;

	const char *pMapName = pSelf->Client()->ServerInfo().m_aMap;
	if(!pMapName || !pMapName[0])
		return;

	const bool NowSaved = pSelf->ToggleSaveMap(pMapName);
	char aBuf[256];
	if(NowSaved)
		str_format(aBuf, sizeof(aBuf), "Saved map '%s' to Saved Maps.", pMapName);
	else
		str_format(aBuf, sizeof(aBuf), "Removed map '%s' from Saved Maps.", pMapName);
	pSelf->GameClient()->m_Chat.AddLine(-2, 0, aBuf);
}

void CSavedMaps::ConAddSavedTag(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CSavedMaps *>(pUserData)->AddGlobalTag(pResult->GetString(0));
}

void CSavedMaps::ConRemoveSavedTag(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CSavedMaps *>(pUserData)->DeleteGlobalTag(pResult->GetString(0));
}

void CSavedMaps::ConRenameSavedTag(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CSavedMaps *>(pUserData)->RenameGlobalTag(pResult->GetString(0), pResult->GetString(1));
}

void CSavedMaps::ConAddSavedMap(IConsole::IResult *pResult, void *pUserData)
{
	const int64_t AddedAt = pResult->NumArguments() > 1 ? static_cast<int64_t>(pResult->GetInteger(1)) : 0;
	static_cast<CSavedMaps *>(pUserData)->AddMap(pResult->GetString(0), AddedAt);
}

void CSavedMaps::ConRemoveSavedMap(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CSavedMaps *>(pUserData)->RemoveMap(pResult->GetString(0));
}

void CSavedMaps::ConTagSavedMap(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CSavedMaps *>(pUserData)->SetMapTag(pResult->GetString(0), pResult->GetString(1), true);
}

void CSavedMaps::ConUntagSavedMap(IConsole::IResult *pResult, void *pUserData)
{
	static_cast<CSavedMaps *>(pUserData)->SetMapTag(pResult->GetString(0), pResult->GetString(1), false);
}

const CSavedMaps::SSavedMapEntry *CSavedMaps::GetEntry(const char *pMapName) const
{
	if(!pMapName || !pMapName[0])
		return nullptr;
	for(const auto &Entry : m_vEntries)
	{
		if(EqualsNoCase(Entry.m_Name, pMapName))
			return &Entry;
	}
	return nullptr;
}

bool CSavedMaps::IsSaved(const char *pMapName) const
{
	return GetEntry(pMapName) != nullptr;
}

bool CSavedMaps::ToggleSaveMap(const char *pMapName)
{
	if(IsSaved(pMapName))
	{
		RemoveMap(pMapName);
		return false;
	}
	AddMap(pMapName);
	return true;
}

bool CSavedMaps::AddMap(const char *pMapName, int64_t AddedAt)
{
	const std::string Trimmed = TrimString(pMapName);
	if(Trimmed.empty() || IsSaved(Trimmed.c_str()))
		return false;

	SSavedMapEntry Entry;
	Entry.m_Name = Trimmed;
	Entry.m_AddedAt = AddedAt > 0 ? AddedAt : static_cast<int64_t>(std::time(nullptr));
	m_vEntries.push_back(std::move(Entry));
	if(!m_LoadingConfig)
	{
		Save();
		RequestMapDetails(Trimmed.c_str());
	}
	return true;
}

bool CSavedMaps::RemoveMap(const char *pMapName)
{
	if(!pMapName || !pMapName[0])
		return false;
	const auto It = std::remove_if(m_vEntries.begin(), m_vEntries.end(), [&](const SSavedMapEntry &Entry) {
		return EqualsNoCase(Entry.m_Name, pMapName);
	});
	if(It == m_vEntries.end())
		return false;
	m_vEntries.erase(It, m_vEntries.end());
	if(!m_LoadingConfig)
		Save();
	return true;
}

bool CSavedMaps::HasTag(const char *pMapName, const char *pTag) const
{
	if(!pTag || !pTag[0])
		return false;
	const SSavedMapEntry *pEntry = GetEntry(pMapName);
	if(!pEntry)
		return false;
	return std::any_of(pEntry->m_vTags.begin(), pEntry->m_vTags.end(), [&](const std::string &T) {
		return EqualsNoCase(T, pTag);
	});
}

bool CSavedMaps::SetMapTag(const char *pMapName, const char *pTag, bool Enabled)
{
	const std::string CleanMap = TrimString(pMapName);
	const std::string CleanTag = TrimString(pTag);
	if(CleanMap.empty() || CleanTag.empty())
		return false;

	if(Enabled && !IsSaved(CleanMap.c_str()))
		AddMap(CleanMap.c_str());

	for(auto &Entry : m_vEntries)
	{
		if(!EqualsNoCase(Entry.m_Name, CleanMap.c_str()))
			continue;

		const auto It = std::find_if(Entry.m_vTags.begin(), Entry.m_vTags.end(), [&](const std::string &T) {
			return EqualsNoCase(T, CleanTag.c_str());
		});
		if(Enabled)
		{
			AddGlobalTag(CleanTag.c_str());
			if(It != Entry.m_vTags.end())
				return false;
			Entry.m_vTags.push_back(CleanTag);
			if(!m_LoadingConfig)
				Save();
			return true;
		}
		else
		{
			if(It == Entry.m_vTags.end())
				return false;
			Entry.m_vTags.erase(It);
			if(!m_LoadingConfig)
				Save();
			return true;
		}
	}
	return false;
}

bool CSavedMaps::ToggleMapTag(const char *pMapName, const char *pTag)
{
	const bool CurrentlyTagged = HasTag(pMapName, pTag);
	SetMapTag(pMapName, pTag, !CurrentlyTagged);
	return !CurrentlyTagged;
}

bool CSavedMaps::AddGlobalTag(const char *pTag)
{
	const std::string CleanTag = TrimString(pTag);
	if(CleanTag.empty())
		return false;
	const bool Exists = std::any_of(m_vTags.begin(), m_vTags.end(), [&](const std::string &T) {
		return EqualsNoCase(T, CleanTag.c_str());
	});
	if(Exists)
		return false;
	m_vTags.push_back(CleanTag);
	if(!m_LoadingConfig)
		Save();
	return true;
}

bool CSavedMaps::RenameGlobalTag(const char *pOldTag, const char *pNewTag)
{
	const std::string CleanNew = TrimString(pNewTag);
	if(!pOldTag || !pOldTag[0] || CleanNew.empty())
		return false;
	if(str_comp_nocase(pOldTag, CleanNew.c_str()) == 0)
		return false;

	bool Duplicate = std::any_of(m_vTags.begin(), m_vTags.end(), [&](const std::string &T) {
		return EqualsNoCase(T, CleanNew.c_str());
	});
	if(Duplicate)
		return false;

	bool Changed = false;
	for(auto &Tag : m_vTags)
	{
		if(EqualsNoCase(Tag, pOldTag))
		{
			Tag = CleanNew;
			Changed = true;
		}
	}
	if(!Changed)
		return false;

	for(auto &Entry : m_vEntries)
	{
		for(auto &Tag : Entry.m_vTags)
		{
			if(EqualsNoCase(Tag, pOldTag))
				Tag = CleanNew;
		}
	}
	if(!m_LoadingConfig)
		Save();
	return true;
}

bool CSavedMaps::DeleteGlobalTag(const char *pTag)
{
	if(!pTag || !pTag[0])
		return false;
	const auto It = std::remove_if(m_vTags.begin(), m_vTags.end(), [&](const std::string &T) {
		return EqualsNoCase(T, pTag);
	});
	if(It == m_vTags.end())
		return false;
	m_vTags.erase(It, m_vTags.end());

	for(auto &Entry : m_vEntries)
	{
		Entry.m_vTags.erase(
			std::remove_if(Entry.m_vTags.begin(), Entry.m_vTags.end(), [&](const std::string &T) {
				return EqualsNoCase(T, pTag);
			}),
			Entry.m_vTags.end());
	}
	if(!m_LoadingConfig)
		Save();
	return true;
}

void CSavedMaps::RequestMapDetails(const char *pMapName, bool Force)
{
	const std::string Key = NormalizeMapKey(pMapName);
	if(Key.empty())
		return;
	auto &Details = m_MapDetails[Key];
	if(!Force && (Details.m_Loaded || Details.m_Loading))
		return;

	if(auto It = m_MapTasks.find(Key); It != m_MapTasks.end())
	{
		if(It->second)
			It->second->Abort();
		m_MapTasks.erase(It);
	}

	Details.m_Loading = true;
	Details.m_Failed = false;

	char aEscaped[256];
	EscapeUrl(aEscaped, sizeof(aEscaped), pMapName);
	char aUrl[512];
	str_format(aUrl, sizeof(aUrl), "https://ddnet.org/maps/?json=%s", aEscaped);

	std::shared_ptr<IHttpRequest> pTask = HttpGet(aUrl);
	pTask->Timeout(CTimeout{10000, 0, 500, 5});
	pTask->LogProgress(HTTPLOG::NONE);
	pTask->FailOnErrorStatus(false);
	Http()->Run(pTask);
	m_MapTasks[Key] = std::move(pTask);
}

const CSavedMaps::SMapDetails *CSavedMaps::GetMapDetails(const char *pMapName) const
{
	const std::string Key = NormalizeMapKey(pMapName);
	if(Key.empty())
		return nullptr;
	auto It = m_MapDetails.find(Key);
	return It != m_MapDetails.end() ? &It->second : nullptr;
}

const CSavedMaps::SPlayerMapStatus *CSavedMaps::GetPlayerMapStatus(const char *pMapName) const
{
	const std::string Key = NormalizeMapKey(pMapName);
	if(Key.empty())
		return nullptr;
	auto It = m_PlayerFinishes.find(Key);
	return It != m_PlayerFinishes.end() ? &It->second : nullptr;
}

void CSavedMaps::RefreshPlayerFinishes(bool Force)
{
	if(Force)
	{
		ResetPlayerTask();
		m_aLoadedPlayerName[0] = '\0';
		m_NextPlayerRetry = 0;
	}
}

void CSavedMaps::ResetPlayerTask()
{
	if(m_pPlayerTask)
		m_pPlayerTask->Abort();
	m_pPlayerTask.reset();
}

void CSavedMaps::StartPlayerTask()
{
	char aEscaped[256];
	EscapeUrl(aEscaped, sizeof(aEscaped), m_aPlayerName);
	char aUrl[512];
	str_format(aUrl, sizeof(aUrl), "https://ddnet.org/players/?json2=%s", aEscaped);

	m_pPlayerTask = HttpGet(aUrl);
	m_pPlayerTask->Timeout(CTimeout{10000, 0, 500, 5});
	m_pPlayerTask->LogProgress(HTTPLOG::NONE);
	m_pPlayerTask->FailOnErrorStatus(false);
	Http()->Run(m_pPlayerTask);
}

void CSavedMaps::ProcessPlayerTask()
{
	if(!m_pPlayerTask || !m_pPlayerTask->Done())
		return;

	bool Success = false;
	if(m_pPlayerTask->State() == EHttpState::DONE && m_pPlayerTask->StatusCode() == 200)
	{
		json_value *pRoot = m_pPlayerTask->ResultJson();
		std::unordered_map<std::string, SPlayerMapStatus> Parsed;
		Success = ParsePlayerFinishesJson(pRoot, Parsed);
		if(Success)
		{
			m_PlayerFinishes = std::move(Parsed);
			str_copy(m_aLoadedPlayerName, m_aPlayerName, sizeof(m_aLoadedPlayerName));
			m_PlayerFinishesLoaded = true;
		}
		if(pRoot)
			json_value_free(pRoot);
	}

	if(!Success)
		m_NextPlayerRetry = time_get() + RETRY_DELAY_SECONDS * time_freq();
	m_pPlayerTask.reset();
}

void CSavedMaps::ProcessMapTasks()
{
	for(auto It = m_MapTasks.begin(); It != m_MapTasks.end();)
	{
		if(!It->second || !It->second->Done())
		{
			++It;
			continue;
		}

		auto &Details = m_MapDetails[It->first];
		bool Success = false;
		if(It->second->State() == EHttpState::DONE && It->second->StatusCode() == 200)
		{
			json_value *pRoot = It->second->ResultJson();
			Success = ParseMapDetailsJson(pRoot, Details);
			if(pRoot)
				json_value_free(pRoot);
		}
		if(!Success)
		{
			Details.m_Loading = false;
			Details.m_Failed = true;
		}
		It = m_MapTasks.erase(It);
	}
}

void CSavedMaps::OnUpdate()
{
	ProcessMapTasks();

	const char *pPlayerName = Client()->PlayerName();
	if(pPlayerName && str_comp(m_aPlayerName, pPlayerName) != 0)
	{
		ResetPlayerTask();
		m_PlayerFinishes.clear();
		m_aLoadedPlayerName[0] = '\0';
		m_NextPlayerRetry = 0;
		m_PlayerFinishesLoaded = false;
		str_copy(m_aPlayerName, pPlayerName, sizeof(m_aPlayerName));
	}

	ProcessPlayerTask();

	if(m_aPlayerName[0] && !m_pPlayerTask && str_comp(m_aPlayerName, m_aLoadedPlayerName) != 0 && time_get() >= m_NextPlayerRetry)
	{
		StartPlayerTask();
	}
}

bool CSavedMaps::LoadLegacyJson()
{
	void *pBuf = nullptr;
	unsigned Length = 0;
	if(!Storage()->ReadFile(LEGACY_SAVED_MAPS_JSON_FILENAME, IStorage::TYPE_ALL, &pBuf, &Length))
		return false;

	json_settings Settings{};
	char aError[256];
	json_value *pRoot = json_parse_ex(&Settings, static_cast<const json_char *>(pBuf), Length, aError);
	free(pBuf);

	if(!pRoot || pRoot->type != json_object)
	{
		if(pRoot)
			json_value_free(pRoot);
		return false;
	}

	const json_value *pTags = json_object_get(pRoot, "tags");
	if(pTags && pTags != &json_value_none && pTags->type == json_array)
	{
		for(unsigned i = 0; i < pTags->u.array.length; ++i)
		{
			const json_value *pTag = pTags->u.array.values[i];
			if(pTag && pTag->type == json_string && pTag->u.string.ptr[0] != '\0')
				m_vTags.emplace_back(pTag->u.string.ptr);
		}
	}

	const json_value *pMaps = json_object_get(pRoot, "maps");
	if(pMaps && pMaps != &json_value_none && pMaps->type == json_array)
	{
		for(unsigned i = 0; i < pMaps->u.array.length; ++i)
		{
			const json_value *pItem = pMaps->u.array.values[i];
			if(!pItem || pItem->type != json_object)
				continue;

			const json_value *pName = json_object_get(pItem, "name");
			if(!pName || pName == &json_value_none || pName->type != json_string || pName->u.string.ptr[0] == '\0')
				continue;

			SSavedMapEntry Entry;
			Entry.m_Name = pName->u.string.ptr;
			Entry.m_AddedAt = static_cast<int64_t>(JsonToDouble(json_object_get(pItem, "added_at")));

			const json_value *pEntryTags = json_object_get(pItem, "tags");
			if(pEntryTags && pEntryTags != &json_value_none && pEntryTags->type == json_array)
			{
				for(unsigned j = 0; j < pEntryTags->u.array.length; ++j)
				{
					const json_value *pTag = pEntryTags->u.array.values[j];
					if(pTag && pTag->type == json_string && pTag->u.string.ptr[0] != '\0')
						Entry.m_vTags.emplace_back(pTag->u.string.ptr);
				}
			}

			m_vEntries.push_back(std::move(Entry));
		}
	}

	json_value_free(pRoot);
	return true;
}

void CSavedMaps::Load()
{
	m_vEntries.clear();
	m_vTags.clear();

	if(Storage()->FileExists(SAVED_MAPS_CFG_FILENAME, IStorage::TYPE_ALL))
	{
		m_LoadingConfig = true;
		Console()->ExecuteFile(SAVED_MAPS_CFG_FILENAME, IConsole::CLIENT_ID_UNSPECIFIED, false, IStorage::TYPE_ALL);
		m_LoadingConfig = false;
		if(m_vTags.empty() && m_vEntries.empty())
			m_vTags = {"Favoritos", "Practicar", "Pendientes"};
		return;
	}

	if(LoadLegacyJson())
	{
		Save();
		return;
	}

	// Default starter tags
	m_vTags = {"Favoritos", "Practicar", "Pendientes"};
	Save();
}

void CSavedMaps::Save() const
{
	if(m_LoadingConfig)
		return;

	IOHANDLE File = Storage()->OpenFile(SAVED_MAPS_CFG_FILENAME, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return;

	const auto WriteLine = [&](const char *pLine) {
		io_write(File, pLine, str_length(pLine));
		io_write_newline(File);
	};

	WriteLine("# fClient Saved Maps");
	for(const auto &Tag : m_vTags)
	{
		char aLine[256];
		str_copy(aLine, "add_saved_tag ");
		AppendEscapedQuoted(aLine, sizeof(aLine), Tag.c_str());
		WriteLine(aLine);
	}

	if(!m_vEntries.empty())
		io_write_newline(File);

	for(const auto &Entry : m_vEntries)
	{
		char aLine[512];
		str_copy(aLine, "add_saved_map ");
		AppendEscapedQuoted(aLine, sizeof(aLine), Entry.m_Name.c_str());
		if(Entry.m_AddedAt > 0)
		{
			char aTs[32];
			str_format(aTs, sizeof(aTs), " %d", static_cast<int>(Entry.m_AddedAt));
			str_append(aLine, aTs);
		}
		WriteLine(aLine);

		for(const auto &Tag : Entry.m_vTags)
		{
			str_copy(aLine, "tag_saved_map ");
			AppendEscapedQuoted(aLine, sizeof(aLine), Entry.m_Name.c_str());
			str_append(aLine, " ");
			AppendEscapedQuoted(aLine, sizeof(aLine), Tag.c_str());
			WriteLine(aLine);
		}
	}

	io_close(File);
}
