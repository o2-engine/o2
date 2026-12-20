#include "o2Editor/stdafx.h"
#include "SetPacksSettings.h"

#include "o2/Config/ProjectConfig.h"
#include "o2/EngineSettings.h"
#include "o2/Utils/FileSystem/FileSystem.h"
#include "o2Editor/Actions/AssetsTrash.h"

namespace Editor
{
    namespace
    {
        int gVersion = 0;
    }

    SetPacksSettingsAction::SetPacksSettingsAction()
    {}

    SetPacksSettingsAction::SetPacksSettingsAction(const PacksConfig& before, const PacksConfig& after, const String& caption):
        before(before), after(after), caption(caption)
    {}

    String SetPacksSettingsAction::GetName() const
    {
        return caption.IsEmpty() ? String("Change packs") : caption;
    }

    void SetPacksSettingsAction::Redo()
    {
        Apply(true);
    }

    void SetPacksSettingsAction::Undo()
    {
        Apply(false);
    }

    int SetPacksSettingsAction::GetVersion()
    {
        return gVersion;
    }

    bool SetPacksSettingsAction::WriteSettings(const String& path, const PacksConfig& config)
    {
        DataDocument data;
        if (!o2FileSystem.IsFileExist(path) || !data.LoadFromFile(path) || !data.IsObject())
            data.SetObject();

        if (data.FindMember("packs"))
            data.RemoveMember("packs");

        if (!(config == PacksConfig()))
            data.AddMember("packs").Set(config);

        return data.SaveToFile(path);
    }

    void SetPacksSettingsAction::Apply(bool newSettings)
    {
        const PacksConfig& config = newSettings ? after : before;
        bool project = settingsPath.IsEmpty();

        if (project)
        {
            o2Config.packs = config;
            WriteSettings(::GetProjectSettingPath(), config);
        }
        else
            WriteSettings(settingsPath, config);

        gVersion++;

        if (marks)
        {
            if (newSettings)
                marks->Redo();
            else
                marks->Undo();
        }
        else if (project)
            AssetsTrash::NotifyAssetsChanged();
    }
}
// --- META ---

DECLARE_CLASS(Editor::SetPacksSettingsAction, Editor__SetPacksSettingsAction);
// --- END META ---
