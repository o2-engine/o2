#pragma once

#include "o2/Config/PacksConfig.h"
#include "o2/Utils/Serialization/Serializable.h"
#include "o2/Utils/Types/String.h"
#include "o2Editor/Actions/IAction.h"
#include "o2Editor/Actions/SetAssetsPack.h"

using namespace o2;

namespace Editor
{
    // ------------------------------------------------------------------------------------------------------------------
    // Changes the packs' settings (ProjectSettings.json "packs": titles, deps, delivery, splits) and, with them, the marks
    // of a rename or a removal: writes the settings file and the project config, then asks for the assets rebuild, which
    // writes the split parts and Packs.json again
    // ------------------------------------------------------------------------------------------------------------------
    class SetPacksSettingsAction: public IAction
    {
    public:
        PacksConfig before;  // @SERIALIZABLE
        PacksConfig after;   // @SERIALIZABLE
        String      caption; // Name in the undo list @SERIALIZABLE

        String                   settingsPath; // ProjectSettings.json written; empty - the project's, and o2Config takes the settings
        Ref<SetAssetsPackAction> marks;        // Marks changed together with the settings

    public:
        // Default constructor
        SetPacksSettingsAction();

        // Constructor with the settings before and after and the name in the undo list
        SetPacksSettingsAction(const PacksConfig& before, const PacksConfig& after, const String& caption);

        // Returns name of action
        String GetName() const override;

        // Writes the new settings and marks
        void Redo() override;

        // Writes the old settings and marks back
        void Undo() override;

        // Returns a number that changes each time the settings are written by any action
        static int GetVersion();

        // Writes the packs section of a ProjectSettings.json in place, the rest of the file as it was; drops it when empty
        static bool WriteSettings(const String& path, const PacksConfig& config);

        SERIALIZABLE(SetPacksSettingsAction);

    protected:
        // Writes the settings and the marks of one side
        void Apply(bool newSettings);
    };
}
// --- META ---

CLASS_BASES_META(Editor::SetPacksSettingsAction)
{
    BASE_CLASS(Editor::IAction);
}
END_META;
CLASS_FIELDS_META(Editor::SetPacksSettingsAction)
{
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(before);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(after);
    FIELD().PUBLIC().SERIALIZABLE_ATTRIBUTE().NAME(caption);
    FIELD().PUBLIC().NAME(settingsPath);
    FIELD().PUBLIC().NAME(marks);
}
END_META;
CLASS_METHODS_META(Editor::SetPacksSettingsAction)
{

    FUNCTION().PUBLIC().CONSTRUCTOR();
    FUNCTION().PUBLIC().CONSTRUCTOR(const PacksConfig&, const PacksConfig&, const String&);
    FUNCTION().PUBLIC().SIGNATURE(String, GetName);
    FUNCTION().PUBLIC().SIGNATURE(void, Redo);
    FUNCTION().PUBLIC().SIGNATURE(void, Undo);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(int, GetVersion);
    FUNCTION().PUBLIC().SIGNATURE_STATIC(bool, WriteSettings, const String&, const PacksConfig&);
    FUNCTION().PROTECTED().SIGNATURE(void, Apply, bool);
}
END_META;
// --- END META ---
