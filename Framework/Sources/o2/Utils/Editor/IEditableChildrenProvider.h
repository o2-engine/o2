#pragma once

#include "o2/EngineSettings.h"
#include "o2/Utils/Types/Containers/Vector.h"
#include "o2/Utils/Types/Ref.h"

namespace o2
{
#if IS_EDITOR
    class SceneEditableObject;
#endif

    // -------------------------------------------------------------------------------------------------------
    // A component with objects of its own that are not actors, shown in the editor's scene tree under its
    // actor, after the child actors. Selected there, they show their fields in the properties window and draw
    // their gizmos (SceneEditableObject::DrawSelectedGizmos). The objects must not be parented anywhere
    // (CanBeParentedTo false): the tree refuses to drop anything into them and them anywhere.
    // When the set or the state of the objects changes, the component calls o2Scene.OnEditableChildrenChanged
    // with its actor. Empty in a build without the editor
    // -------------------------------------------------------------------------------------------------------
    class IEditableChildrenProvider
    {
#if IS_EDITOR
    public:
        virtual ~IEditableChildrenProvider() = default;

        // Returns the objects shown under the actor. The component keeps them alive while they are shown: the tree
        // holds them by pointers
        virtual Vector<Ref<SceneEditableObject>> GetEditableChildren() const = 0;
#endif
    };
}
