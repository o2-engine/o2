#include "o2/stdafx.h"
#include "EditorVectorUIFixture.h"

#include "o2/Scene/UI/Widgets/VerticalScrollBar.h"
#include "o2/Utils/Test/AppTestDriver.h"
#include "o2Editor/Windows/TreeWindow/SceneHierarchyTree.h"
#include "o2Editor/Windows/TreeWindow/TreeWindow.h"

using namespace o2;
using namespace Editor;
using namespace EditorVectorUITest;

namespace
{
    struct WheelDriver
    {
        EditorShell& shell;

        void Step(int frames = 1)
        {
            for (int i = 0; i < frames; i++)
            {
                shell.Update(1.0f/60.0f);
                {
                    PushEditorScopeOnStack scope;
                    o2Render.Begin();
                    o2Render.SetCamera(Camera());
                    shell.Draw();
                    o2UI.DrawCurrentLayerTopWidgets();
                    o2Render.End();
                }
                AppTestDriver::PumpFrames(1);
            }
        }

        void Move(const Vec2F& point)
        {
            o2Input.OnCursorMoved(point, 0);
            Step(2);
        }

        void Wheel(float delta)
        {
            o2Input.OnMouseWheel(delta);
            Step(3);
        }
    };

    // Root actors enough to overflow the tree window
    struct LongScene
    {
        Vector<Ref<Actor>> actors;

        LongScene()
        {
            ForcePopEditorScopeOnStack scope;

            for (int i = 0; i < 80; i++)
            {
                auto actor = mmake<Actor>(ActorCreateMode::InScene);
                actor->name = String::Format("Actor %i", i);
                actors.Add(actor);
            }

            o2Scene.UpdateAddedEntities();
            o2Scene.UpdateTransforms();
        }

        ~LongScene()
        {
            ForcePopEditorScopeOnStack scope;

            actors.Clear();
            o2Scene.Clear(true);
            o2Scene.UpdateDestroyingEntities();
        }
    };
}

struct TreeWheelScrollUI: EditorVectorUIFixture {};

// The wheel over the actors' tree scrolls it while its scroll bar is still hidden
TEST_F(TreeWheelScrollUI, WheelScrollsTheActorsTree)
{
    BuildStyle(false);
    EditorShell shell(MakeLayout("scene window", "assets window", "properties window"));
    LongScene scene;
    WheelDriver driver{ shell };

    auto tree = o2EditorTree.GetSceneTree();
    ASSERT_TRUE(tree);
    tree->UpdateNodesView();
    driver.Step(5);

    RectF treeRect = tree->layout->GetWorldRect();
    ASSERT_GT(Math::Abs(tree->GetScrollRange().Height()), 0.0f) << "the tree must overflow";

    driver.Move(treeRect.Center());
    ASSERT_TRUE(tree->GetVerticalScrollbar());
    ASSERT_FALSE(tree->GetVerticalScrollbar()->IsEnabledInHierarchy()) << "the bar shows only after a scroll";

    float before = tree->GetScroll().y;
    driver.Wheel(-240.0f);
    float after = tree->GetScroll().y;

    EXPECT_NE(before, after) << "the wheel over the tree did not scroll it";
}
