#include "o2/stdafx.h"
#include <gtest/gtest.h>

#include "o2/Scene/Component.h"
#include "o2/Scene/UI/Widgets/Button.h"
#include "o2/Scene/UI/Widgets/EditBox.h"
#include "o2/Scene/UI/Widgets/Toggle.h"
#include "o2/Utils/Editor/IEditableChildrenProvider.h"
#include "o2Editor/Windows/TreeWindow/SceneHierarchyTree.h"
#include "support/EditorTestScene.h"

using namespace o2;
using namespace Editor;
using namespace Editor::Tests;

namespace
{
    // An object of a component: neither an actor nor a place for actors
    class VirtualObject: public SceneEditableObject
    {
    public:
        WeakRef<SceneEditableObject> parent;

        VirtualObject(RefCounter* refCounter): SceneEditableObject(refCounter) {}

        Ref<SceneEditableObject> GetEditableParent() const override { return parent.Lock(); }
        bool CanBeParentedTo(const Type& parentType) override { return false; }
    };

    class ProviderComponent: public Component, public IEditableChildrenProvider
    {
    public:
        Vector<Ref<SceneEditableObject>> objects;

        Vector<Ref<SceneEditableObject>> GetEditableChildren() const override { return objects; }
    };

    struct ProviderActor
    {
        Ref<Actor>                    actor = MakeActor();
        Ref<ProviderComponent>        provider = mmake<ProviderComponent>();
        Ref<SceneEditableObject>      editable = DynamicCast<SceneEditableObject>(actor);
        Ref<VirtualObject>            object = mmake<VirtualObject>();

        ProviderActor()
        {
            actor->AddComponent(provider);
            object->parent = editable;
            provider->objects.Add(object);
        }
    };
}

// The objects of a component follow the child actors of its actor
TEST(EditableChildrenProvider, ObjectsFollowChildActors)
{
    SceneCleanGuard guard;
    ProviderActor owner;
    auto child = MakeActor();
    child->SetParent(owner.actor);
    TickScene();

    auto children = owner.editable->GetEditableChildren();
    ASSERT_EQ(children.Count(), 2);
    EXPECT_EQ(children[0], DynamicCast<SceneEditableObject>(child));
    EXPECT_EQ(children[1], Ref<SceneEditableObject>(owner.object));
    EXPECT_EQ(owner.object->GetEditableParent(), owner.editable);
}

// An actor dropped after the objects of a component goes after the child actors, not out of their range
TEST(EditableChildrenProvider, ActorDroppedAfterObjectsGoesLast)
{
    SceneCleanGuard guard;
    ProviderActor owner;
    auto first = MakeActor();
    first->SetParent(owner.actor);
    auto dropped = MakeActor();
    TickScene();

    auto editableDropped = DynamicCast<SceneEditableObject>(dropped);
    owner.editable->AddEditableChild(editableDropped, owner.editable->GetEditableChildren().Count());
    TickScene();

    auto children = owner.editable->GetEditableChildren();
    ASSERT_EQ(children.Count(), 3);
    EXPECT_EQ(children[0], DynamicCast<SceneEditableObject>(first));
    EXPECT_EQ(children[1], editableDropped);
    EXPECT_EQ(children[2], Ref<SceneEditableObject>(owner.object));
}

// The tree refuses a drop of actors into an object that can't hold them, or of the objects anywhere
TEST(EditableChildrenProvider, TreeRefusesDropsIntoObjects)
{
    SceneCleanGuard guard;
    ProviderActor owner;
    auto other = MakeActor();
    TickScene();

    auto actors = AsEditable({ other });
    Vector<Ref<SceneEditableObject>> objects = { owner.object };

    EXPECT_TRUE(SceneHierarchyTree::CanReparent(actors, owner.editable));
    EXPECT_TRUE(SceneHierarchyTree::CanReparent(actors, nullptr));
    EXPECT_FALSE(SceneHierarchyTree::CanReparent(actors, owner.object));
    EXPECT_FALSE(SceneHierarchyTree::CanReparent(objects, owner.editable));
    EXPECT_FALSE(SceneHierarchyTree::CanReparent(objects, nullptr));
}

// A component's call about its objects reaches the tree's event
TEST(EditableChildrenProvider, ChangesReachTheTreeEvent)
{
    SceneCleanGuard guard;
    ProviderActor owner;

    Ref<SceneEditableObject> notified;
    Function<void(const Ref<SceneEditableObject>&)> handler = [&](const Ref<SceneEditableObject>& x) { notified = x; };
    o2Scene.onEditableChildrenChanged += handler;
    o2Scene.OnEditableChildrenChanged(owner.editable);
    o2Scene.onEditableChildrenChanged -= handler;

    EXPECT_EQ(notified, owner.editable);
}
