#include "o2Editor/stdafx.h"
#include "SceneEditScreen.h"

#include "o2/Events/ShortcutKeysListener.h"
#include "o2/Physics/PhysicsWorld.h"
#include "o2/Render/Pipeline/RenderPipeline.h"
#include "o2/Render/Resources/Material.h"
#include "o2/Render/Meshes/Mesh.h"
#include "o2/Render/Render.h"
#include "o2/Render/Sprite.h"
#include "o2/Render/VectorGraphics/VectorSprite.h"
#include "o2/Scene/Actor.h"
#include "o2/Scene/CameraActor.h"
#include "o2/Scene/Component.h"
#include "o2/Scene/Components/ParticlesEmitterComponent.h"
#include "o2/Scene/Scene.h"
#include "o2/Scene/SceneLayerRef.h"
#include "o2/Scene/UI/UIManager.h"
#include "o2/Scene/UI/WidgetLayer.h"
#include "o2/Scene/UI/Widgets/Tree.h"
#include "o2/Utils/Math/Math.h"
#include "o2Editor/Windows/AssetsWindow/AssetsIconsScroll.h"
#include "o2Editor/Actions/Select.h"
#include "o2Editor/EditorApplication.h"
#include "o2Editor/Tools/FrameTool.h"
#include "o2Editor/Tools/IEditorTool.h"
#include "o2Editor/Tools/MoveTool.h"
#include "o2Editor/Tools/RotateTool.h"
#include "o2Editor/Tools/ScaleTool.h"
#include "o2Editor/Tools/SelectionTool.h"
#include "o2Editor/ToolsPanel.h"
#include "o2Editor/UIRoot.h"
#include "o2Editor/Windows/WindowsManager.h"
#include "o2Editor/Windows/PropertiesWindow/PropertiesWindow.h"
#include "o2Editor/Windows/SceneWindow/SceneDragHandle.h"
#include "o2Editor/Windows/SceneWindow/SceneEditorLayer.h"
#include "o2Editor/Windows/TreeWindow/DrawOrderTree.h"
#include "o2Editor/Windows/TreeWindow/SceneHierarchyTree.h"
#include "o2Editor/Windows/TreeWindow/TreeWindow.h"
#include "o2Editor/Windows/WindowsManager.h"
#include "o2Editor/Windows/SceneWindow/SceneWindow.h"
#include "o2/Scene/SceneDrawableCategory.h"
#include "o2Editor/UI/Style/EditorTheme.h"
#include "o2Editor/Tools/ITransformTool.h"
#include "o2Editor/Windows/SceneWindow/ScenePickMenu.h"

DECLARE_SINGLETON(Editor::SceneEditScreen);

namespace Editor
{
    SceneEditScreen::SceneEditScreen(RefCounter* refCounter):
        Singleton<SceneEditScreen>(refCounter), ScrollView(refCounter)
    {
        InitializeTools();
        SelectTool<MoveTool>();

        mLeftTopWidgetsContainer = InitializeWidgetsContainer(BaseCorner::LeftTop);
        mRightTopWidgetsContainer = InitializeWidgetsContainer(BaseCorner::RightTop);
        mLeftBottomWidgetsContainer = InitializeWidgetsContainer(BaseCorner::LeftBottom);
        mRightBottomWidgetsContainer = InitializeWidgetsContainer(BaseCorner::RightBottom);
    }

    SceneEditScreen::SceneEditScreen(RefCounter* refCounter, const SceneEditScreen& other) :
        SceneEditScreen(refCounter)
    {}

    SceneEditScreen::~SceneEditScreen()
    {
        // The scene outlives a screen that is freed with its editor
        if (Scene::IsSingletonInitialzed())
            o2Scene.onObjectsChanged -= Function<void(Vector<Ref<SceneEditableObject>>)>(this, &SceneEditScreen::OnSceneChanged);
    }

    void SceneEditScreen::Draw()
	{
        ScrollView::Draw();

 		if (mEnabledTool)
 			mEnabledTool->DrawScreen();
 
 		mEditorLayers.SortBy<int>([](auto& l) { return l->GetOrder(); });
 
 		for (auto& layer : mEditorLayers)
 		{
 			if (layer->IsEnabled() && IsLayerEnabled(layer->GetName()))
 				layer->DrawOverScene();
 		}

        DrawGizmos3D();
    }

    void SceneEditScreen::NeedRedraw()
    {
        mNeedRedraw = true;
    }

#undef DrawText

    void SceneEditScreen::Update(float dt)
    {
        Widget::Update(dt);

        if (m3DMode)
        {
            UpdateScreenSpaceCamera();
            UpdateFlyNavigation(dt);
        }
        else
            UpdateCamera(dt);

        o2Scene.CheckChangedObjects();

        for (auto& layer : mEditorLayers)
        {
            if (layer->IsEnabled() && IsLayerEnabled(layer->GetName()))
                layer->Update(dt);
        }

        for (auto& tool : mTools)
            tool->Update(dt);
    }

    bool SceneEditScreen::IsScrollable() const
    {
        return true;
    }

    Vec2F SceneEditScreen::ScreenToScenePoint(const Vec2F& point)
    {
        if (m3DMode)
        {
            Vec2F result;
            if (mView3D.ScreenToPlanePoint(ScreenToViewportPoint(point), GetViewportSize(), result))
                return result;

            return mView3D.target.XY();
        }

        return ScreenToLocalPoint(point);
    }

    Vec2F SceneEditScreen::SceneToScreenPoint(const Vec2F& point)
    {
        if (m3DMode)
            return ViewportToScreenPoint(mView3D.PlanePointToScreen(point, GetViewportSize()));

        return LocalToScreenPoint(point);
    }

    Vec2F SceneEditScreen::ScreenToSceneVector(const Vec2F& point)
    {
        if (m3DMode)
        {
            Vec2F center = layout->GetWorldRect().Center();
            return ScreenToScenePoint(center + point) - ScreenToScenePoint(center);
        }

        return point * mViewCamera.GetScale2D();
    }

    Vec2F SceneEditScreen::SceneToScreenVector(const Vec2F& point)
    {
        if (m3DMode)
        {
            Vec2F base = mView3D.target.XY();
            return SceneToScreenPoint(base + point) - SceneToScreenPoint(base);
        }

        return point / mViewCamera.GetScale2D();
    }

    void SceneEditScreen::SetView3DMode(bool enabled)
    {
        if (m3DMode == enabled)
            return;

        float halfFovTan = Math::Sin(mView3D.fov*0.5f)/Math::Cos(mView3D.fov*0.5f);
        float viewportHeight = GetViewportSize().y;

        if (enabled)
        {
            mView3D.target = Vec3F(mViewCamera.GetPosition2D(), 0.0f);
            mView3D.distance = Math::Clamp(viewportHeight*mViewCamera.GetScale().y/(2.0f*halfFovTan),
                                           SceneView3DState::minDistance, SceneView3DState::maxDistance);

            m3DMode = true;
            UpdateScreenSpaceCamera();
        }
        else
        {
            m3DMode = false;
            SetFlyNavigation3D(false);
            mAltOrbit3D = false;

            float scale = 2.0f*mView3D.distance*halfFovTan/viewportHeight;
            mViewCamera.SetPosition2D(mView3D.target.XY());
            mViewCamera.SetScale2D(Vec2F(scale, scale));
            mViewCameraTargetPos = mViewCamera.GetPosition2D();
            mViewCameraTargetScale = mViewCamera.GetScale2D();

            UpdateLocalScreenTransforms();
            OnCameraTransformChanged();
        }

        mNeedRedraw = true;

        onView3DModeChanged(m3DMode);
    }

    bool SceneEditScreen::IsView3DMode() const
    {
        return m3DMode;
    }

    SceneView3DState& SceneEditScreen::GetView3DState()
    {
        return mView3D;
    }

    SceneGizmos& SceneEditScreen::GetGizmos()
    {
        return mGizmos;
    }

    void SceneEditScreen::SetSelectionVisible(bool visible)
    {
        mSelectionVisible = visible;
    }

    bool SceneEditScreen::IsSelectionVisible() const
    {
        return mSelectionVisible;
    }

    bool SceneEditScreen::ScreenToZAxisPoint(const Vec2F& screenPoint, const Vec2F& planeAnchor, float& z)
    {
        if (!m3DMode)
            return false;

        return mView3D.ScreenToVerticalAxisZ(ScreenToViewportPoint(screenPoint), GetViewportSize(), planeAnchor, z);
    }

    bool SceneEditScreen::ScreenToWorldAxisParam(const Vec2F& screenPoint, const Vec3F& axisOrigin,
                                                 const Vec3F& axisDir, float& param)
    {
        if (!m3DMode)
            return false;

        return mView3D.ScreenToAxisParam(ScreenToViewportPoint(screenPoint), GetViewportSize(), axisOrigin, axisDir, param);
    }

    bool SceneEditScreen::ScreenToWorldPlanePoint(const Vec2F& screenPoint, const Vec3F& planeOrigin,
                                                  const Vec3F& planeNormal, Vec3F& result)
    {
        if (!m3DMode)
            return false;

        return mView3D.ScreenToPlanePoint3D(ScreenToViewportPoint(screenPoint), GetViewportSize(),
                                            planeOrigin, planeNormal, result);
    }

    Vec2F SceneEditScreen::World3DToScreenPoint(const Vec3F& worldPoint)
    {
        return ViewportToScreenPoint(mView3D.WorldToScreen(worldPoint, GetViewportSize()));
    }

    bool SceneEditScreen::ScreenToWorldRay(const Vec2F& screenPoint, Vec3F& origin, Vec3F& direction)
    {
        if (!m3DMode)
            return false;

        return mView3D.GetScreenRay(ScreenToViewportPoint(screenPoint), GetViewportSize(), origin, direction);
    }

    bool SceneEditScreen::IsFlyNavigation3D() const
    {
        return mFlyNavigation3D;
    }

    Vec2F SceneEditScreen::GetViewportSize() const
    {
        Vec2F size = layout->GetWorldRect().Size();
        return Vec2F(Math::Max(size.x, 1.0f), Math::Max(size.y, 1.0f));
    }

    Vec2F SceneEditScreen::ScreenToViewportPoint(const Vec2F& point) const
    {
        RectF rect = layout->GetWorldRect();
        return point - Vec2F(rect.left, rect.bottom);
    }

    Vec2F SceneEditScreen::ViewportToScreenPoint(const Vec2F& point) const
    {
        RectF rect = layout->GetWorldRect();
        return point + Vec2F(rect.left, rect.bottom);
    }

    void SceneEditScreen::UpdateScreenSpaceCamera()
    {
        Camera camera = mViewCamera;
        camera.SetPosition2D(layout->GetWorldRect().Center());
        camera.SetScale2D(Vec2F(1.0f, 1.0f));
        camera.SetAngle(0.0f);

        mViewCameraTargetPos = camera.GetPosition2D();
        mViewCameraTargetScale = camera.GetScale2D();

        if (camera != mViewCamera)
        {
            mViewCamera = camera;
            UpdateLocalScreenTransforms();
            OnCameraTransformChanged();
            mNeedRedraw = true;
        }
    }

    void SceneEditScreen::SetFlyNavigation3D(bool active)
    {
        if (mFlyNavigation3D == active)
            return;

        mFlyNavigation3D = active;

        // Fly navigation owns the keyboard: WASD/QE must not trigger tool shortcuts
        if (ShortcutKeysListenersManager::IsSingletonInitialzed())
            ShortcutKeysListenersManager::SetSuppressed(active);
    }

    void SceneEditScreen::UpdateFlyNavigation(float dt)
    {
        if (!mFlyNavigation3D)
            return;

        if (!o2Input.IsRightMouseDown())
        {
            SetFlyNavigation3D(false);
            return;
        }

        // X11 backend reports letter keys as lower case keysyms
        auto isKeyDown = [](char upper) { return o2Input.IsKeyDown(upper) || o2Input.IsKeyDown(upper - 'A' + 'a'); };

        Vec3F direction;
        if (isKeyDown('W')) direction.z += 1.0f;
        if (isKeyDown('S')) direction.z -= 1.0f;
        if (isKeyDown('D')) direction.x += 1.0f;
        if (isKeyDown('A')) direction.x -= 1.0f;
        if (isKeyDown('E')) direction.y += 1.0f;
        if (isKeyDown('Q')) direction.y -= 1.0f;

        if (direction.Length() < FLT_EPSILON)
            return;

        float speed = mView3D.distance*(o2Input.IsKeyDown(VK_SHIFT) ? 3.0f : 1.0f);
        mView3D.Fly(direction.Normalized()*speed*dt);
        mViewCameraMoved = true;
        mNeedRedraw = true;
    }

    Input::Cursor SceneEditScreen::ToSceneCursor(const Input::Cursor& cursor)
    {
        if (!m3DMode)
            return cursor;

        Input::Cursor result = cursor;
        result.position = ScreenToScenePoint(cursor.position);
        result.delta = result.position - ScreenToScenePoint(cursor.position - cursor.delta);
        return result;
    }

    void SceneEditScreen::InitializeTools()
    {
        mTools.Add(mmake<SelectionTool>());
        mTools.Add(mmake<MoveTool>());
        mTools.Add(mmake<RotateTool>());
        mTools.Add(mmake<ScaleTool>());
        mTools.Add(mmake<FrameTool>());
    }

    Ref<HorizontalLayout> SceneEditScreen::InitializeWidgetsContainer(BaseCorner baseCorner)
    {
        auto controlsWidget = mmake<HorizontalLayout>();
        *controlsWidget->layout = WidgetLayout::BothStretch();
        controlsWidget->baseCorner = baseCorner;
        controlsWidget->spacing = 5;
        controlsWidget->expandHeight = false;
        controlsWidget->expandWidth = false;
        controlsWidget->border = BorderF(5, 5, 5, 5);
        controlsWidget->layout->pivot2D = Vec2F(1, 1);
        AddInternalWidget(controlsWidget);

        return controlsWidget;
    }

    bool SceneEditScreen::IsHandleWorking(const Input::Cursor& cursor) const
    {
        return false;
    }

    void SceneEditScreen::OnObjectsSelectedFromThis()
    {
        mSelectedFromThis = true;

        if (TreeWindow::IsSingletonInitialzed())
            o2EditorTree.SetSelectedObjects(mSelectedObjects);

        if (mEnabledTool)
            mEnabledTool->OnObjectsSelectionChanged(mSelectedObjects);

        onSelectionChanged(mSelectedObjects);

        if (PropertiesWindow::IsSingletonInitialzed())
            o2EditorPropertiesWindow.SetTargets(mSelectedObjects.Convert<IObject*>([](auto x) { return (IObject*)x.Get(); }));
    }

    void SceneEditScreen::RedrawContent()
    {
        // The scene pass draws scene layers content, which may contain this widget itself
        // (editor UI in tests, nested views), so the nested redraw is cut off
        if (mIsRedrawingContent)
            return;

        mIsRedrawingContent = true;

        // In 3D mode the whole scene pass is drawn with the perspective camera in plane coordinates,
        // then the screen-space camera is restored for drag handles overlay
        Camera screenCamera;
        if (m3DMode)
        {
            screenCamera = o2Render.GetCamera();

            Camera viewCamera = mView3D.BuildCamera();
            o2Render.SetCamera(viewCamera);

            Draw3DGrid();
            DrawObjects3D(viewCamera);
        }
        else
        {
            DrawGrid();
            DrawObjects();
        }

        o2Debug.Draw(false);
        DrawSelection();
        DrawGizmos2D();

        for (auto& layer : mEditorLayers)
        {
            if (layer->IsEnabled() && IsLayerEnabled(layer->GetName()))
                layer->DrawScene();
        }

        if (mEnabledTool)
        {
            mEnabledTool->DrawScene();
            mEnabledTool->mNeedRedraw = false;
		}

        if (m3DMode)
            o2Render.SetCamera(screenCamera);

		for (auto& handle : mDragHandles)
			handle->Draw();

        mIsRedrawingContent = false;
    }

    void SceneEditScreen::Draw3DGrid()
    {
        Vec3F cameraPos = mView3D.GetCameraPosition();
        float referenceSize = Math::Max(mView3D.distance, Math::Abs(cameraPos.z))*0.5f;

        float minCellSize = 0.000001f;
        float maxCellSize = 1000000.0f;
        float cellSize = minCellSize;
        while (cellSize < maxCellSize)
        {
            float next = cellSize*10.0f;
            if (referenceSize > cellSize && referenceSize <= next)
                break;

            cellSize = next;
        }

        // Grid follows the camera ground point and reaches far enough to look infinite from any view
        const int halfCells = 120;
        float extent = cellSize*(float)halfCells;

        Vec2F center = cameraPos.XY();
        Vec2F gridOrigin(Math::Round(center.x/cellSize)*cellSize,
                         Math::Round(center.y/cellSize)*cellSize);

        float tenCellsSize = cellSize*10.0f;
        Color4 cellColorSmoothed = Math::Lerp(mGridColor, mBackColor, 0.7f);

        for (int i = -halfCells; i <= halfCells; i++)
        {
            float d = (float)i*cellSize;
            float xv = gridOrigin.x + d;
            float yv = gridOrigin.y + d;

            float rdx = Math::Abs(xv/tenCellsSize - Math::Floor(xv/tenCellsSize));
            float rdy = Math::Abs(yv/tenCellsSize - Math::Floor(yv/tenCellsSize));
            bool xTen = rdx < 0.05f || rdx > 0.95f;
            bool yTen = rdy < 0.05f || rdy > 0.95f;

            if (verGridEnabled)
            {
                o2Render.DrawLine(Vec2F(gridOrigin.x - extent, yv), Vec2F(gridOrigin.x + extent, yv),
                                  yTen ? mGridColor : cellColorSmoothed);
            }

            if (horGridEnabled)
            {
                o2Render.DrawLine(Vec2F(xv, gridOrigin.y - extent), Vec2F(xv, gridOrigin.y + extent),
                                  xTen ? mGridColor : cellColorSmoothed);
            }
        }
    }

    void SceneEditScreen::DrawObjects()
    {
        if (TreeWindow::IsSingletonInitialzed() && o2EditorTree.GetSceneTree()->IsEditorWatching())
        {
            static bool drawing = false;
            if (drawing)
                return;

            drawing = true;
            //EditorUIRoot.GetRootWidget()->Draw();
            drawing = false;

            mNeedRedraw = true;
            return;
        }

        DrawScenePipeline();
    }

    void SceneEditScreen::DrawObjects3D(const Camera& viewCamera)
    {
        if (TreeWindow::IsSingletonInitialzed() && o2EditorTree.GetSceneTree()->IsEditorWatching())
        {
            mNeedRedraw = true;
            return;
        }

        DrawScenePipeline();
    }

    void SceneEditScreen::SetStableCameraMode(bool stable)
    {
        if (IsStableCameraMode() != stable)
            SetRenderMode(stable ? SceneRenderMode::Stable : SceneRenderMode::Camera);
    }

    bool SceneEditScreen::IsStableCameraMode() const
    {
        return mRenderMode != SceneRenderMode::Camera;
    }

    void SceneEditScreen::SetRenderMode(SceneRenderMode mode)
    {
        if (mRenderMode == mode)
            return;

        bool wasStable = IsStableCameraMode();
        mRenderMode = mode;
        NeedRedraw();

        onRenderModeChanged(mode);
        if (wasStable != IsStableCameraMode())
            onStableCameraModeChanged(IsStableCameraMode());
    }

    SceneRenderMode SceneEditScreen::GetRenderMode() const
    {
        return mRenderMode;
    }

    String SceneEditScreen::GetRenderModeIcon(SceneRenderMode mode)
    {
        switch (mode)
        {
            case SceneRenderMode::Camera:          return "ui/UI4_render_camera_icon.svg";
            case SceneRenderMode::Stable:          return "ui/UI4_render_stable_icon.svg";
            case SceneRenderMode::Unlit:           return "ui/UI4_render_unlit_icon.svg";
            case SceneRenderMode::Wireframe:       return "ui/UI4_render_wireframe_icon.svg";
            case SceneRenderMode::ShadedWireframe: return "ui/UI4_render_shaded_wireframe_icon.svg";
            case SceneRenderMode::Overdraw:        return "ui/UI4_render_overdraw_icon.svg";
        }

        return "";
    }

    String SceneEditScreen::GetRenderModeName(SceneRenderMode mode)
    {
        switch (mode)
        {
            case SceneRenderMode::Camera:          return "Scene camera";
            case SceneRenderMode::Stable:          return "Stable camera";
            case SceneRenderMode::Unlit:           return "Unlit";
            case SceneRenderMode::Wireframe:       return "Wireframe";
            case SceneRenderMode::ShadedWireframe: return "Shaded wireframe";
            case SceneRenderMode::Overdraw:        return "Overdraw";
        }

        return "";
    }

    const Ref<RenderPipeline>& SceneEditScreen::GetEditRenderPipeline() const
    {
        return mEditPipeline;
    }

    Ref<RenderPipeline> SceneEditScreen::ResolveScenePipeline() const
    {
        if (mRenderMode == SceneRenderMode::Camera && !o2Scene.GetCameras().IsEmpty())
        {
            if (auto sceneCamera = o2Scene.GetCameras()[0].Lock())
            {
                if (auto pipeline = sceneCamera->GetRenderPipeline())
                    return pipeline;
            }
        }

        return CameraActor::GetDefaultRenderPipeline();
    }

    void SceneEditScreen::DrawScenePipeline()
    {
        o2Scene.BeginDrawingScene();

        Ref<RenderPipeline> sourcePipeline = ResolveScenePipeline();

        // Run our own clone so the edit view's deferred pass state doesn't collide with the Game
        // window, which executes the scene camera's pipeline instance in the same frame. Re-clone
        // only when the source pipeline changes (scene reload, camera/pipeline edit).
        if (mEditPipelineSource != sourcePipeline.Get())
        {
            mEditPipeline = sourcePipeline->CloneAsRef<RenderPipeline>();
            mEditPipelineSource = sourcePipeline.Get();
        }

        Ref<RenderPipeline> pipeline = mEditPipeline ? mEditPipeline : sourcePipeline;

        RenderPassContext context;
        context.camera = o2Render.GetCamera();
        context.fillBackground = false;

        for (auto& layer : o2Scene.GetLayers())
        {
            if (layer->IsVisible())
                context.layers.Add(layer);
        }

        bool rawAlbedo = ScenePassFilters::IsRawAlbedoMode();
        if (mRenderMode == SceneRenderMode::Unlit)
            ScenePassFilters::SetRawAlbedoMode(true);

        // The scene window looks at the game: vector sprites keep the detail of the game window under the zoom
        auto detailView = VectorSprite::GetDetailView();
        VectorSprite::SetDetailView(VectorSprite::DetailView::Developer);

        if (mRenderMode == SceneRenderMode::Overdraw)
        {
            // The overdraw heat adds up over a dark background
            Camera sceneCamera = o2Render.GetCamera();
            o2Render.SetCamera(Camera());

            Vec2F half = Vec2F(o2Render.GetCurrentResolution())*0.5f;
            o2Render.DrawFilledPolygon({ Vec2F(-half.x, -half.y), Vec2F(half.x, -half.y), Vec2F(half.x, half.y),
                                         Vec2F(-half.x, half.y) }, Color4(14, 14, 18));

            o2Render.SetCamera(sceneCamera);
            o2Render.SetDebugDrawMode(Render::DebugDrawMode::Overdraw, Color4(30, 12, 4));
        }
        else if (mRenderMode == SceneRenderMode::Wireframe)
        {
            o2Render.SetDebugDrawMode(Render::DebugDrawMode::Wireframe,
                                      EditorTheme::IsDark() ? Color4(190, 196, 204) : Color4(40, 44, 52));
        }

        pipeline->Execute(context);

        if (mRenderMode == SceneRenderMode::ShadedWireframe)
        {
            o2Render.SetDebugDrawMode(Render::DebugDrawMode::Wireframe, Color4(0, 0, 0, 150));
            pipeline->Execute(context);
        }

        o2Render.SetDebugDrawMode(Render::DebugDrawMode::Normal);
        ScenePassFilters::SetRawAlbedoMode(rawAlbedo);
        VectorSprite::SetDetailView(detailView);

        o2Scene.EndDrawingScene();

        o2Physics.DrawDebug();
    }

    void SceneEditScreen::DrawSelection()
    {
        if (mSelectionVisible)
        {
            if (m3DMode)
                DrawSelectionOutline(SceneDrawableCategory::Scene3D);
            else
            {
                DrawSelectionOutline(SceneDrawableCategory::Scene2D);

                if (mSelectedObjects.Count() == 1)
                {
                    DrawObjectSelection(mSelectedObjects[0], mSelectedObjectColor);
                }
                else
                {
                    for (auto& object : mSelectedObjects)
                        DrawObjectSelection(object, mMultiSelectedObjectColor);
                }
            }
        }

        DrawHoverOutline();
    }

    void SceneEditScreen::DrawHoverOutline()
    {
        auto object = mHoverObject.Lock();
        if (!object)
            return;

        Color4 color = EditorTheme::Get().hoverOutline;
        Vector<Ref<SceneEditableObject>> objects = { object };

        // In 3D the flat content lies on the plane and is drawn by the same camera, so both kinds are outlined
        Vector<SceneDrawableCategory> categories = { SceneDrawableCategory::Scene2D };
        if (m3DMode)
            categories.Add(SceneDrawableCategory::Scene3D);

        DrawObjectsOutline(objects, categories, color, mHoverMaskTarget, mHoverOutlineQuad);

        if (!m3DMode)
            DrawObjectSelection(object, color);
    }

    void SceneEditScreen::SetHoverObject(const Ref<SceneEditableObject>& object)
    {
        if (mHoverObject.Lock() == object)
            return;

        mHoverObject = object;
        mNeedRedraw = true;
    }

    Ref<SceneEditableObject> SceneEditScreen::GetHoverObject() const
    {
        return mHoverObject.Lock();
    }

    // Adds the visible layers with drawables under the scene point, sublayers included
    static void CollectLayersUnderPoint(const Vector<Ref<WidgetLayer>>& layers, const Vec2F& point,
                                        Vector<Ref<SceneEditableObject>>& result);

    // Returns true when one of the layers or their sublayers draws something seen at the scene point
    static bool AnyLayerUnderPoint(const Vector<Ref<WidgetLayer>>& layers, const Vec2F& point);

    // An actor that draws only particles is seen where its live particles are: an idle emitter of a pool draws nothing.
    // 1 - seen at the point, 0 - not, -1 - it draws something else, its transform decides
    static int ParticlesUnderPoint(const Ref<Actor>& actor, const Vec2F& point, bool hasRay, const Vec3F& rayOrigin,
                                   const Vec3F& rayDirection);

    Vector<Ref<SceneEditableObject>> SceneEditScreen::GetObjectsUnderPoint(const Vec2F& screenPoint)
    {
        Vector<Ref<SceneEditableObject>> result;

        Vec2F scenePoint = ScreenToScenePoint(screenPoint);
        Vec3F rayOrigin, rayDirection;
        bool hasRay = m3DMode && ScreenToWorldRay(screenPoint, rayOrigin, rayDirection);

        for (auto& objectWeak : o2Scene.GetDrawnEditableObjects())
        {
            auto object = objectWeak.Lock();
            if (!object || object->IsLockedInHierarchy() || result.Contains(object) || DynamicCast<WidgetLayer>(object))
                continue;

            // A widget is under the cursor where its layers draw something; one without them only holds others,
            // and is listed among the skipped ancestors
            if (auto widget = DynamicCast<Widget>(object))
            {
                if (AnyLayerUnderPoint(widget->GetLayers(), scenePoint))
                    result.Add(object);

                if (Widget::isEditorLayersVisible)
                    CollectLayersUnderPoint(widget->GetLayers(), scenePoint, result);

                continue;
            }

            // A camera's frame covers what it shows, the camera itself draws nothing there
            if (DynamicCast<CameraActor>(object))
                continue;

            if (auto actor = DynamicCast<Actor>(object))
            {
                int particles = ParticlesUnderPoint(actor, scenePoint, hasRay, rayOrigin, rayDirection);
                if (particles >= 0)
                {
                    if (particles > 0)
                        result.Add(object);

                    continue;
                }
            }

            float distance;
            bool hit = hasRay && ITransformTool::RayIntersectsObject3D(object, rayOrigin, rayDirection, distance);
            if (!hit)
                hit = object->GetTransform().IsPointInside(scenePoint);

            if (hit)
                result.Add(object);
        }

        return result;
    }

    bool SceneEditScreen::ShowPickMenu(const Vec2F& screenPoint)
    {
        auto objects = GetObjectsUnderPoint(screenPoint);
        if (objects.IsEmpty())
            return false;

        if (!mPickMenu)
        {
            PushEditorScopeOnStack scope;

            auto style = o2UI.GetWidgetStyle<ContextMenu>("standard");
            auto makeMenu = [&](const String& name) {
                auto menu = style ? mmake<ScenePickMenu>(*style) : mmake<ScenePickMenu>();
                menu->name = name;
                AddInternalWidget(menu);
                return menu;
            };

            mPickMenu = makeMenu("scene pick menu");
            mPickMenu->SetParentsMenu(makeMenu("scene pick parents menu"));

            mPickMenu->onHoverChanged = [&](const Ref<SceneEditableObject>& object) { SetHoverObject(object); };
            mPickMenu->onPicked = [&](const Ref<SceneEditableObject>& object) { PickObject(object); };
        }

        mPickMenu->Show(objects, screenPoint);
        return true;
    }

    const Ref<ScenePickMenu>& SceneEditScreen::GetPickMenu() const
    {
        return mPickMenu;
    }

    void SceneEditScreen::PickObject(const Ref<SceneEditableObject>& object)
    {
        if (!object)
            return;

        auto before = mSelectedObjects;

        SetHoverObject(nullptr);
        ClearSelectionWithoutAction(false);
        SelectObjectWithoutAction(object);

        if (TreeWindow::IsSingletonInitialzed())
            o2EditorTree.HighlightObjectTreeNode(object);

        if (SceneWindow::IsSingletonInitialzed())
            o2EditorSceneWindow.DoneAction(mmake<SelectAction>(mSelectedObjects, before));
    }

    void SceneEditScreen::BeginOrbit3D()
    {
        if (mSelectedObjects.IsEmpty())
        {
            mOrbitPivot3D = mView3D.target;
            return;
        }

        // The middle of what the selection draws: a model's origin is often at its feet
        o2::AABB bounds;
        if (ITransformTool::GetSelectionBounds3D(mSelectedObjects, bounds))
            mOrbitPivot3D = bounds.GetCenter();
        else
            mOrbitPivot3D = ITransformTool::GetSelectionCenter3D(mSelectedObjects);
    }

    void SceneEditScreen::Orbit3D(const Vec2F& cursorDelta)
    {
        if (cursorDelta.Length() < Math::Epsilon)
            return;

        mView3D.OrbitAround(mOrbitPivot3D, Vec2F(-cursorDelta.x, cursorDelta.y)*0.005f);
        mViewCameraMoved = true;
        mNeedRedraw = true;
    }

    void SceneEditScreen::CollectDrawableComponents(const Ref<Actor>& actor, SceneDrawableCategory category,
                                                    Vector<Ref<Component>>& components)
    {
        if (!actor || !actor->IsEnabledInHierarchy())
            return;

        for (auto& component : actor->GetComponents())
        {
            if (component->GetSceneDrawableCategory() == category && component->IsEnabledInHierarchy() &&
                !components.Contains(component))
            {
                components.Add(component);
            }
        }

        for (auto& child : actor->GetChildren())
            CollectDrawableComponents(child, category, components);
    }

    void SceneEditScreen::CollectDrawableWidgets(const Ref<Actor>& actor, Vector<Ref<Widget>>& widgets)
    {
        if (!actor || !actor->IsEnabledInHierarchy())
            return;

        auto widget = DynamicCast<Widget>(actor);
        if (widget && !widget->GetLayers().IsEmpty() && !widgets.Contains(widget))
            widgets.Add(widget);

        for (auto& child : actor->GetChildren())
            CollectDrawableWidgets(child, widgets);
    }

    // A widget layer with its enabled sublayers, as the widget draws them
    static void DrawLayerSelectionMask(const Ref<WidgetLayer>& layer)
    {
        if (!layer->IsEnabled())
            return;

        if (layer->GetDrawable())
            layer->Draw();

        for (auto& child : layer->GetChildren())
            DrawLayerSelectionMask(child);
    }

    // A layer is seen when it, its parent layers and its widget are enabled
    static bool IsLayerShown(const Ref<WidgetLayer>& layer)
    {
        auto owner = layer->GetOwnerWidget().Lock();
        if (!owner || !owner->IsEnabledInHierarchy())
            return false;

        for (auto it = layer; it; it = it->GetParent().Lock())
        {
            if (!it->IsEnabled())
                return false;
        }

        return true;
    }

    // A layer that draws something seen at the point: shown, not transparent (as the layers of the other states are)
    static bool IsLayerSeenAt(const Ref<WidgetLayer>& layer, const Vec2F& point)
    {
        return layer->GetDrawable() && layer->GetResTransparency() > 0.01f && IsLayerShown(layer) &&
            layer->GetTransform().IsPointInside(point);
    }

    static void CollectLayersUnderPoint(const Vector<Ref<WidgetLayer>>& layers, const Vec2F& point,
                                        Vector<Ref<SceneEditableObject>>& result)
    {
        for (auto& layer : layers)
        {
            if (IsLayerSeenAt(layer, point) && !result.Contains(layer))
                result.Add(layer);

            CollectLayersUnderPoint(layer->GetChildren(), point, result);
        }
    }

    static int ParticlesUnderPoint(const Ref<Actor>& actor, const Vec2F& point, bool hasRay, const Vec3F& rayOrigin,
                                   const Vec3F& rayDirection)
    {
        bool anyEmitter = false;
        for (auto& component : actor->GetComponents())
        {
            if (!component->IsEnabledInHierarchy() || !dynamic_cast<IDrawable*>(component.Get()))
                continue;

            auto emitter = DynamicCast<ParticlesEmitterComponent>(component);
            if (!emitter)
                return -1;

            anyEmitter = true;

            o2::AABB bounds;
            if (!emitter->GetParticlesBounds(bounds))
                continue;

            float distance;
            if ((hasRay && emitter->Is3D()) ? bounds.IntersectsRay(rayOrigin, rayDirection, distance) :
                RectF(bounds.min.XY(), bounds.max.XY()).IsInside(point))
            {
                return 1;
            }
        }

        return anyEmitter ? 0 : -1;
    }

    static bool AnyLayerUnderPoint(const Vector<Ref<WidgetLayer>>& layers, const Vec2F& point)
    {
        for (auto& layer : layers)
        {
            if (IsLayerSeenAt(layer, point) || AnyLayerUnderPoint(layer->GetChildren(), point))
                return true;
        }

        return false;
    }

    void SceneEditScreen::DrawSelectionOutline(SceneDrawableCategory category)
    {
        DrawObjectsOutline(mSelectedObjects, { category }, mSelectionOutlineColor, mSelectionMaskTarget, mSelectionOutlineQuad);
    }

    void SceneEditScreen::DrawObjectsOutline(const Vector<Ref<SceneEditableObject>>& objects,
                                             const Vector<SceneDrawableCategory>& categories, const Color4& color,
                                             TextureRef& maskTarget, Ref<Mesh>& quad)
    {
        bool flat = categories.Contains(SceneDrawableCategory::Scene2D);

        Vector<Ref<Component>> components;
        Vector<Ref<Widget>> widgets;
        Vector<Ref<WidgetLayer>> layers;
        for (auto& object : objects)
        {
            if (auto actor = DynamicCast<Actor>(object))
            {
                for (auto category : categories)
                    CollectDrawableComponents(actor, category, components);

                if (flat)
                    CollectDrawableWidgets(actor, widgets);
            }
            else if (auto layer = DynamicCast<WidgetLayer>(object))
            {
                if (flat && IsLayerShown(layer) && !layers.Contains(layer))
                    layers.Add(layer);
            }
        }

        if (components.IsEmpty() && widgets.IsEmpty() && layers.IsEmpty())
            return;

        Vec2I targetSize = o2Render.GetCurrentResolution();
        if (targetSize.x < 1 || targetSize.y < 1)
            return;

        if (!maskTarget || (Vec2I)maskTarget->GetSize() != targetSize)
            maskTarget = TextureRef(targetSize, TextureFormat::R8G8B8A8, Texture::Usage::RenderTarget);

        if (!mSelectionOutlineMaterial)
        {
            mSelectionOutlineMaterial = Material::CreateFromBuiltinShaders("SelectionOutline");
            if (mSelectionOutlineMaterial)
            {
                mSelectionOutlineMaterial->AddParam(mmake<ShaderParamVec2>("u_texelSize", Vec2F()));
                mSelectionOutlineMaterial->Build();
            }
        }

        if (!mSelectionOutlineMaterial || !mSelectionOutlineMaterial->IsReady())
            return;

        if (!quad)
            quad = mmake<Mesh>(TextureRef(), 4, 2);

        // Silhouette mask: selected content rendered into an offscreen target, alpha marks coverage
        o2Render.PushRenderTargets({ maskTarget });
        o2Render.Clear(Color4(0.0f, 0.0f, 0.0f, 0.0f));

        // Avoid redrawing every child mesh for large selections.
        constexpr int detailedOutlineComponentLimit = 32;
        bool boundsDrawn = components.Count() > detailedOutlineComponentLimit &&
                           DrawSelectionBoundsMask(components);

        if (!boundsDrawn)
        {
            for (auto& component : components)
                component->Draw();
        }

        // Only the layers: Widget::Draw also registers the widget for input and draws its children
        for (auto& widget : widgets)
        {
            for (auto& layer : widget->GetLayers())
                DrawLayerSelectionMask(layer);
        }

        for (auto& layer : layers)
        {
            if (!widgets.Contains(layer->GetOwnerWidget().Lock()))
                DrawLayerSelectionMask(layer);
        }

        o2Render.PopRenderTargets();

        DynamicCast<ShaderParamVec2>(mSelectionOutlineMaterial->GetShaderParam("u_texelSize"))
            ->SetValue(Vec2F(1.0f/(float)targetSize.x, 1.0f/(float)targetSize.y));
        mSelectionOutlineMaterial->InvalidateHash();

        Camera sceneCamera = o2Render.GetCamera();
        o2Render.SetCamera(Camera());

        Vec2F halfSize = (Vec2F)o2Render.GetCurrentResolution()*0.5f;
        ULong colorValue = color.ABGR();

        quad->SetMaterial(mSelectionOutlineMaterial);
        quad->SetTexture(maskTarget);

        // The mask target is rendered y-flipped like any render target, the quad samples it back upright
        Vertex* vertices = quad->GetVertices<Vertex>();
        vertices[0] = Vertex(-halfSize.x, halfSize.y, 0.0f, colorValue, 0.0f, 1.0f);
        vertices[1] = Vertex(halfSize.x, halfSize.y, 0.0f, colorValue, 1.0f, 1.0f);
        vertices[2] = Vertex(halfSize.x, -halfSize.y, 0.0f, colorValue, 1.0f, 0.0f);
        vertices[3] = Vertex(-halfSize.x, -halfSize.y, 0.0f, colorValue, 0.0f, 0.0f);

        VertexIndex* indexes = quad->GetIndexes();
        indexes[0] = 0; indexes[1] = 1; indexes[2] = 2;
        indexes[3] = 0; indexes[4] = 2; indexes[5] = 3;

        quad->vertexCount = 4;
        quad->polyCount = 2;

        quad->Draw();

        o2Render.SetCamera(sceneCamera);
    }

    bool SceneEditScreen::DrawSelectionBoundsMask(const Vector<Ref<Component>>& components)
    {
        AABB combinedBounds;
        bool hasBounds = false;
        for (auto& component : components)
        {
            AABB componentBounds;
            if (!component->Get3DDrawableBounds(componentBounds))
                continue;

            if (hasBounds)
                combinedBounds.Include(componentBounds);
            else
            {
                combinedBounds = componentBounds;
                hasBounds = true;
            }
        }

        if (!hasBounds)
            return false;

        if (!mSelectionBoundsMesh)
            mSelectionBoundsMesh = mmake<Mesh>(TextureRef(), 8, 12);

        // Avoid a zero-thickness box disappearing because of face culling.
        constexpr float minimumThickness = 0.001f;
        for (int axis = 0; axis < 3; axis++)
        {
            if (combinedBounds.max[axis] - combinedBounds.min[axis] < minimumThickness)
            {
                combinedBounds.min[axis] -= minimumThickness*0.5f;
                combinedBounds.max[axis] += minimumThickness*0.5f;
            }
        }

        const Vec3F& min = combinedBounds.min;
        const Vec3F& max = combinedBounds.max;
        ULong color = Color4::White().ABGR();
        Vertex* vertices = mSelectionBoundsMesh->GetVertices<Vertex>();
        vertices[0] = Vertex(min.x, min.y, min.z, color, 0.0f, 0.0f);
        vertices[1] = Vertex(max.x, min.y, min.z, color, 1.0f, 0.0f);
        vertices[2] = Vertex(max.x, max.y, min.z, color, 1.0f, 1.0f);
        vertices[3] = Vertex(min.x, max.y, min.z, color, 0.0f, 1.0f);
        vertices[4] = Vertex(min.x, min.y, max.z, color, 0.0f, 0.0f);
        vertices[5] = Vertex(max.x, min.y, max.z, color, 1.0f, 0.0f);
        vertices[6] = Vertex(max.x, max.y, max.z, color, 1.0f, 1.0f);
        vertices[7] = Vertex(min.x, max.y, max.z, color, 0.0f, 1.0f);

        static const VertexIndex boxIndexes[] = {
            0, 2, 1, 0, 3, 2, // min z
            4, 5, 6, 4, 6, 7, // max z
            0, 1, 5, 0, 5, 4, // min y
            3, 7, 6, 3, 6, 2, // max y
            0, 4, 7, 0, 7, 3, // min x
            1, 2, 6, 1, 6, 5  // max x
        };

        memcpy(mSelectionBoundsMesh->GetIndexes(), boxIndexes, sizeof(boxIndexes));
        mSelectionBoundsMesh->vertexCount = 8;
        mSelectionBoundsMesh->polyCount = 12;
        mSelectionBoundsMesh->SetMaterial(nullptr);
        mSelectionBoundsMesh->Draw();
        return true;
    }

    void SceneEditScreen::DrawGizmos2D()
    {
        if (m3DMode)
            return;

        mGizmos.Draw(mSelectedObjects, [](const Vec3F& worldPoint) { return Vec2F(worldPoint.x, worldPoint.y); });
    }

    void SceneEditScreen::DrawGizmos3D()
    {
        if (!m3DMode)
            return;

        Vec3F clipPlaneOrigin, clipPlaneNormal;
        mView3D.GetNearClipPlane(clipPlaneOrigin, clipPlaneNormal);

        // The view-projection is built once for the whole gizmos pass: a wireframe scene projects
        // thousands of points, and rebuilding the camera matrices per point dominates the frame
        Vec2F viewportSize = GetViewportSize();
        Mat4 viewProjection = mView3D.GetViewProjection(viewportSize);

        mGizmos.Draw(mSelectedObjects,
                     [&](const Vec3F& worldPoint) {
                         return ViewportToScreenPoint(mView3D.WorldToScreen(worldPoint, viewportSize, viewProjection));
                     },
                     clipPlaneOrigin, clipPlaneNormal);
    }


    void SceneEditScreen::DrawObjectSelection(const Ref<SceneEditableObject>& object, const Color4& color)
    {
        if (!object->IsSupportsTransforming())
            return;

        o2Render.DrawAABasis(object->GetTransform(), color, color, color);
        // 
        //     auto bs = actor->transform->GetWorldNonSizedBasis();
        //     o2Render.DrawLine(bs.offs, bs.offs + bs.xv*100.0f);
        //     o2Render.DrawLine(bs.offs, bs.offs + bs.yv*100.0f);
    }

    void SceneEditScreen::SelectObjects(const Vector<Ref<SceneEditableObject>>& objects, bool additive /*= true*/)
    {
        auto prevSelectedObjects = mSelectedObjects;

        SelectObjectsWithoutAction(objects, additive);

        if (mSelectedObjects != prevSelectedObjects)
        {
            auto selectionAction = mmake<SelectAction>(mSelectedObjects, prevSelectedObjects);
            o2EditorSceneWindow.DoneAction(selectionAction);
        }
    }

    void SceneEditScreen::SelectObject(const Ref<SceneEditableObject>& actor, bool additive /*= true*/)
    {
        auto prevSelectedObjects = mSelectedObjects;

        SelectObjectWithoutAction(actor, additive);

        if (mSelectedObjects != prevSelectedObjects)
        {
            auto selectionAction = mmake<SelectAction>(mSelectedObjects, prevSelectedObjects);
            o2EditorSceneWindow.DoneAction(selectionAction);
        }
    }

    void SceneEditScreen::SelectAllObjects()
    {
        auto prevSelectedObjects = mSelectedObjects;

        mSelectedObjects.Clear();
        for (auto& [ptr, weak] : o2Scene.GetAllActors())
        {
            auto a = weak.Lock();
            if (a && !a->IsLockedInHierarchy())
                mSelectedObjects.Add(DynamicCast<SceneEditableObject>(a));
        }

        mNeedRedraw = true;
        OnObjectsSelectedFromThis();

        if (mSelectedObjects != prevSelectedObjects)
        {
            auto selectionAction = mmake<SelectAction>(mSelectedObjects, prevSelectedObjects);
            o2EditorSceneWindow.DoneAction(selectionAction);
        }
    }

    void SceneEditScreen::ClearSelection()
    {
        auto prevSelectedObjects = mSelectedObjects;

        ClearSelectionWithoutAction();

        if (mSelectedObjects != prevSelectedObjects)
        {
            auto selectionAction = mmake<SelectAction>(mSelectedObjects, prevSelectedObjects);
            o2EditorSceneWindow.DoneAction(selectionAction);
        }
    }

    void SceneEditScreen::SelectObjectsByIdsWithoutAction(const Vector<SceneUID>& ids)
    {
        mSelectedObjects.Clear();
        for (auto id : ids)
        {
            if (auto obj = o2Scene.GetEditableObjectByID(id))
                mSelectedObjects.Add(obj);
        }

        UpdateTopSelectedObjects();
        OnObjectsSelectedFromThis();
        mNeedRedraw = true;
    }

    const Ref<HorizontalLayout>& SceneEditScreen::GetLeftTopWidgetsContainer()
    {
        return mLeftTopWidgetsContainer;
    }

    const Ref<HorizontalLayout>& SceneEditScreen::GetRightTopWidgetsContainer()
    {
        return mRightTopWidgetsContainer;
    }

    const Ref<HorizontalLayout>& SceneEditScreen::GetLeftBottomWidgetsContainer()
    {
        return mLeftBottomWidgetsContainer;
    }

    const Ref<HorizontalLayout>& SceneEditScreen::GetRightBottomWidgetsContainer()
    {
        return mRightBottomWidgetsContainer;
    }

    void SceneEditScreen::AddEditorLayer(const Ref<SceneEditorLayer>& layer)
    {
        mEditorLayers.Add(layer);
    }

    void SceneEditScreen::RemoveEditorLayer(const Ref<SceneEditorLayer>& layer)
    {
        mEditorLayers.Remove(layer);
    }

    void SceneEditScreen::SetLayerEnabled(const String& name, bool enabled)
    {
        mEditorLayersEnabled[name] = enabled;
    }

    bool SceneEditScreen::IsLayerEnabled(const String& name) const
    {
        bool enabled = true;
        mEditorLayersEnabled.TryGetValue(name, enabled);
        return enabled;
    }

    void SceneEditScreen::SelectTool(const Ref<IEditTool>& tool)
    {
        if (tool == mEnabledTool)
            return;

        if (mEnabledTool)
            mEnabledTool->OnDisabled();

        mEnabledTool = tool;
        if (auto toggle = mEnabledTool->GetPanelToggle())
            toggle->SetValue(true);

        if (mEnabledTool)
            mEnabledTool->OnEnabled();
    }

    const Ref<IEditTool>& SceneEditScreen::GetSelectedTool() const
    {
        return mEnabledTool;
    }

    void SceneEditScreen::AddTool(const Ref<IEditTool>& tool)
    {
        mTools.Add(tool);
        o2EditorTools.AddToolToggle(tool->GetPanelToggle());
    }

    void SceneEditScreen::RemoveTool(const Ref<IEditTool>& tool)
    {
        if (tool == mEnabledTool)
        {
            if (!mTools.IsEmpty())
                SelectTool(mTools[0]);
            else
                SelectTool(nullptr);
        }

        mTools.Remove(tool);
        o2EditorTools.RemoveToolToggle(tool->GetPanelToggle());
    }

    const Vector<Ref<IEditTool>>& SceneEditScreen::GetTools() const
    {
        return mTools;
    }

    const Vector<Ref<SceneEditableObject>>& SceneEditScreen::GetSelectedObjects() const
    {
        return mSelectedObjects;
    }

    const Vector<Ref<SceneEditableObject>>& SceneEditScreen::GetTopSelectedObjects() const
    {
        return mTopSelectedObjects;
    }

    const Color4& SceneEditScreen::GetSingleObjectSelectionColor() const
    {
        return mSelectedObjectColor;
    }

    const Color4& SceneEditScreen::GetManyObjectsSelectionColor() const
    {
        return mMultiSelectedObjectColor;
    }

    bool SceneEditScreen::IsUnderPoint(const Vec2F& point)
    {
        return true;
    }

    Ref<RefCounterable> SceneEditScreen::CastToRefCounterable(const Ref<SceneEditScreen>& ref)
    {
        return DynamicCast<Singleton<SceneEditScreen>>(ref);
    }

    void SceneEditScreen::BindSceneTree()
    {
        o2EditorTree.GetSceneTree()->onObjectsSelectionChanged += THIS_FUNC(OnTreeSelectionChanged);
        o2EditorTree.GetDrawOrderTree()->onObjectsSelectionChanged += THIS_FUNC(OnTreeSelectionChanged);

        o2Scene.onObjectsChanged += Function<void(Vector<Ref<SceneEditableObject>>)>(this, &SceneEditScreen::OnSceneChanged);
    }

    void SceneEditScreen::OnTreeSelectionChanged(Vector<Ref<SceneEditableObject>> selectedObjects)
    {
        if (mSelectedFromThis)
        {
            mSelectedFromThis = false;
            return;
        }

        auto prevSelectedObjects = mSelectedObjects;

        mSelectedObjects = selectedObjects;
        mNeedRedraw = true;

        UpdateTopSelectedObjects();

        if (mEnabledTool)
            mEnabledTool->OnObjectsSelectionChanged(mSelectedObjects);

        auto selectedIObjects = mSelectedObjects.Convert<IObject*>([](auto& x) { return dynamic_cast<IObject*>(x.Get()); });

        if (mSelectedObjects != prevSelectedObjects ||
            selectedIObjects != o2EditorPropertiesWindow.GetTargets())
        {
            auto selectionAction = mmake<SelectAction>(mSelectedObjects, prevSelectedObjects);
            if (auto sceneWindow = o2EditorWindows.GetWindow<SceneWindow>())
                sceneWindow->DoneAction(selectionAction);

            onSelectionChanged(mSelectedObjects);
            o2EditorPropertiesWindow.SetTargets(selectedIObjects);
        }
    }

    void SceneEditScreen::UpdateTopSelectedObjects()
    {
        mTopSelectedObjects.Clear();
        for (auto& object : mSelectedObjects)
        {
            bool processing = true;

            auto parent = object->GetEditableParent();
            while (parent)
            {
                if (mSelectedObjects.Contains([&](auto x) { return parent == x; }))
                {
                    processing = false;
                    break;
                }

                parent = parent->GetEditableParent();
            }

            if (processing)
                mTopSelectedObjects.Add(object);
        }
    }

    void SceneEditScreen::OnSceneChanged(Vector<Ref<SceneEditableObject>> actors)
    {
        mNeedRedraw = true;

        if (mEnabledTool)
            mEnabledTool->OnSceneChanged(actors);
    }

    void SceneEditScreen::OnSceneChanged()
    {
        mNeedRedraw = true;
    }

    void SceneEditScreen::ClearSelectionWithoutAction(bool sendSelectedMessage /*= true*/)
    {
        mSelectedObjects.Clear();
        mTopSelectedObjects.Clear();
        mNeedRedraw = true;

        if (sendSelectedMessage)
            OnObjectsSelectedFromThis();
    }

    void SceneEditScreen::SelectObjectsWithoutAction(Vector<Ref<SceneEditableObject>> objects, bool additive /*= true*/)
    {
        if (!additive)
            mSelectedObjects.Clear();

        mSelectedObjects.Add(objects);
        mNeedRedraw = true;

        UpdateTopSelectedObjects();
        OnObjectsSelectedFromThis();
    }

    void SceneEditScreen::SelectObjectWithoutAction(const Ref<SceneEditableObject>& object, bool additive /*= true*/)
    {
        if (!additive)
            mSelectedObjects.Clear();

        mSelectedObjects.Add(object);
        mNeedRedraw = true;

        UpdateTopSelectedObjects();
        OnObjectsSelectedFromThis();
    }

    void SceneEditScreen::OnDropped(const Ref<ISelectableDragableObjectsGroup>& group)
    {
        auto assetsScroll = DynamicCast<AssetsIconsScrollArea>(group);
        if (!assetsScroll)
            return;

        assetsScroll->RegObjectsCreationAction();

        o2UI.FocusWidget(o2EditorTree.GetSceneTree());
        o2EditorTree.GetSceneTree()->SetSelectedObjects(assetsScroll->mInstantiatedSceneDragObjects);

        assetsScroll->mInstantiatedSceneDragObjects.Clear();

        o2Application.SetCursor(CursorType::Arrow);
    }

    void SceneEditScreen::OnDragEnter(const Ref<ISelectableDragableObjectsGroup>& group)
    {
        auto assetsScroll = DynamicCast<AssetsIconsScrollArea>(group);
        if (!assetsScroll)
            return;

        assetsScroll->InstantiateDraggingAssets();
        if (assetsScroll->mInstantiatedSceneDragObjects.Count() > 0)
            o2Application.SetCursor(CursorType::Hand);
    }

    void SceneEditScreen::OnDraggedAbove(const Ref<ISelectableDragableObjectsGroup>& group)
    {
        auto assetsScroll = DynamicCast<AssetsIconsScrollArea>(group);
        if (!assetsScroll)
            return;

        for (auto& object : assetsScroll->mInstantiatedSceneDragObjects)
        {
            object->UpdateTransform();
            Basis transform = object->GetTransform();
            transform.origin = ScreenToScenePoint(o2Input.cursorPos) - (transform.xv + transform.yv) * 0.5f;
            object->SetTransform(transform);
        }
    }

    void SceneEditScreen::OnDragExit(const Ref<ISelectableDragableObjectsGroup>& group)
    {
        auto assetsScroll = DynamicCast<AssetsIconsScrollArea>(group);
        if (!assetsScroll)
            return;

        assetsScroll->ClearInstantiatedDraggingAssets();
        o2Application.SetCursor(CursorType::Arrow);

        mNeedRedraw = true;
    }

    bool SceneEditScreen::IsInputTransparent() const
    {
        return true;
    }

    void SceneEditScreen::OnScrolled(float scroll)
    {
        if (m3DMode)
        {
            mView3D.Zoom(1.0f - scroll*mViewCameraScaleSence);
            mNeedRedraw = true;
        }
        else
            ScrollView::OnScrolled(scroll);

        if (mEnabledTool)
            mEnabledTool->OnScrolled(scroll);
    }

    void SceneEditScreen::OnKeyPressed(const Input::Key& key)
    {
        // Fly navigation owns the keyboard: WASD/QE must not reach mode toggles and tool handlers
        if (mFlyNavigation3D)
            return;

        if (key == '3' && (!SceneWindow::IsSingletonInitialzed() || o2EditorSceneWindow.IsFocused()))
            SetView3DMode(!m3DMode);

        if (mEnabledTool)
            mEnabledTool->OnKeyPressed(key);
    }

    void SceneEditScreen::OnKeyReleased(const Input::Key& key)
    {
        // Releases pass through even while flying, so tools can close held-key actions
        if (mEnabledTool)
            mEnabledTool->OnKeyReleased(key);
    }

    void SceneEditScreen::OnKeyStayDown(const Input::Key& key)
    {
        if (mFlyNavigation3D)
            return;

        if (mEnabledTool)
            mEnabledTool->OnKeyStayDown(key);
    }

    void SceneEditScreen::OnCursorPressed(const Input::Cursor& cursor)
    {
        if (mParentWidget)
			mParentWidget.Lock()->Focus();

        o2EditorTree.OnSceneFocused();

        if (m3DMode && o2Input.IsKeyDown(VK_MENU))
        {
            mAltOrbit3D = true;
            BeginOrbit3D();
            return;
        }

        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorPressed(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorReleased(const Input::Cursor& cursor)
    {
        if (mAltOrbit3D)
        {
            mAltOrbit3D = false;
            return;
        }

        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorReleased(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorPressBreak(const Input::Cursor& cursor)
    {
        if (mAltOrbit3D)
        {
            mAltOrbit3D = false;
            return;
        }

        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorPressBreak(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorStillDown(const Input::Cursor& cursor)
    {
        if (mAltOrbit3D)
        {
            Orbit3D(cursor.delta);
            return;
        }

        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorStillDown(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorMoved(const Input::Cursor& cursor)
    {
        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorMoved(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorEnter(const Input::Cursor& cursor)
    {
        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorEnter(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorExit(const Input::Cursor& cursor)
    {
        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorExit(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorRightMousePressed(const Input::Cursor& cursor)
	{
		if (mParentWidget)
			mParentWidget.Lock()->Focus();

		o2EditorTree.OnSceneFocused();

        if (m3DMode)
            SetFlyNavigation3D(true);

        // The cursor in the screen space: in 2D the events come in the scene space of the view
        mRightMousePressPoint = o2Input.GetCursorPos();
        mRightMouseTravel = 0.0f;

        if (mEnabledTool && !IsHandleWorking(cursor))
            mEnabledTool->OnCursorRightMousePressed(ToSceneCursor(cursor));

        ScrollView::OnCursorRightMousePressed(cursor);
    }

    void SceneEditScreen::OnCursorRightMouseStayDown(const Input::Cursor& cursor)
    {
        mRightMouseTravel = Math::Max(mRightMouseTravel, (o2Input.GetCursorPos() - mRightMousePressPoint).Length());

        if (m3DMode)
        {
            if (cursor.delta.Length() > Math::Epsilon)
            {
                mView3D.Look(Vec2F(-cursor.delta.x, cursor.delta.y)*0.005f);
                mViewCameraMoved = true;
                mNeedRedraw = true;
            }
        }
        else
            ScrollView::OnCursorRightMouseStayDown(cursor);

        if (mEnabledTool)
            mEnabledTool->OnCursorRightMouseStayDown(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorRightMouseReleased(const Input::Cursor& cursor)
    {
        SetFlyNavigation3D(false);

        if (mEnabledTool)
            mEnabledTool->OnCursorRightMouseReleased(ToSceneCursor(cursor));

        ScrollView::OnCursorRightMouseReleased(cursor);

        // A right click that didn't move the view picks from the objects under the cursor
        const float clickTravel = 3.0f;
        if (mRightMouseTravel < clickTravel && !IsHandleWorking(cursor))
            ShowPickMenu(o2Input.GetCursorPos());
    }

    void SceneEditScreen::OnCursorMiddleMousePressed(const Input::Cursor& cursor)
    {
        if (m3DMode)
            BeginOrbit3D();

        if (mEnabledTool)
            mEnabledTool->OnCursorMiddleMousePressed(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorMiddleMouseStayDown(const Input::Cursor& cursor)
    {
        // As in Unity's orbit: the middle button turns the view around the selection, with shift it pans
        if (m3DMode && cursor.delta.Length() > Math::Epsilon)
        {
            if (o2Input.IsKeyDown(VK_SHIFT))
            {
                mView3D.Pan(cursor.delta, GetViewportSize());
                mViewCameraMoved = true;
                mNeedRedraw = true;
            }
            else
                Orbit3D(cursor.delta);
        }

        if (mEnabledTool)
            mEnabledTool->OnCursorMiddleMouseStayDown(ToSceneCursor(cursor));
    }

    void SceneEditScreen::OnCursorMiddleMouseReleased(const Input::Cursor& cursor)
    {
        if (mEnabledTool)
            mEnabledTool->OnCursorMiddleMouseReleased(ToSceneCursor(cursor));
    }
}

DECLARE_TEMPLATE_CLASS(o2::LinkRef<Editor::SceneEditScreen>);
// --- META ---

ENUM_META(Editor::SceneRenderMode, Editor__SceneRenderMode)
{
    ENUM_ENTRY(Camera);
    ENUM_ENTRY(Overdraw);
    ENUM_ENTRY(ShadedWireframe);
    ENUM_ENTRY(Stable);
    ENUM_ENTRY(Unlit);
    ENUM_ENTRY(Wireframe);
}
END_ENUM_META;

DECLARE_CLASS(Editor::SceneEditScreen, Editor__SceneEditScreen);
// --- END META ---
