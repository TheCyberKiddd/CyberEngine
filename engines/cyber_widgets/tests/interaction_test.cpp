#include <cyber/engine_test/test.h>
#include <cyber/memory/heap_allocator.h>
#include <cyber/widgets/widgets.h>

#if CE_PLATFORM_WINDOWS

using namespace cyber;
using namespace cyber::widgets;

namespace
{

struct Fixture
{
    memory::HeapAllocator allocator;
    OffscreenHost host{allocator};
    Context context{host, allocator};

    Fixture()
    {
        CE_REQUIRE(context.Initialize(1.0f).IsOk());
        context.SetViewportSize(400, 300);
    }

    // Wraps a single widget in a padded stack and lays it out.
    template <typename T>
    T* Mount(T* widget)
    {
        auto* stack = context.Create<Stack>(0.0f, 10.0f);
        stack->AddChild(widget);
        context.SetRoot(stack);
        context.Layout();
        return widget;
    }

    void Click(Vec2 at, Modifiers modifiers = Modifiers::None)
    {
        context.HandleMouseMove(at, modifiers);
        context.HandleMouseDown(at, MouseButton::Left, modifiers);
        context.HandleMouseUp(at, MouseButton::Left, modifiers);
    }

    void Type(const char* text)
    {
        for (const char* c = text; *c != '\0'; ++c)
        {
            context.HandleText(static_cast<u32>(*c), Modifiers::None);
        }
    }

    void Key(cyber::widgets::Key key, Modifiers modifiers = Modifiers::None)
    {
        context.HandleKeyDown(key, modifiers, false);
        context.HandleKeyUp(key, modifiers);
    }

    void Settle()
    {
        for (int i = 0; i < 120; ++i)
        {
            host.Advance(1.0 / 60.0);
            context.Update();
            context.Layout();
        }
    }
};

NumberFieldDesc LocationDesc()
{
    NumberFieldDesc desc;
    desc.label = "X";
    desc.unit = " m";
    desc.dragStep = 0.01;
    desc.clickStep = 0.1;
    desc.snapStep = 1.0;
    desc.decimals = 4;
    desc.trimZeros = true;
    return desc;
}

}  // namespace

CE_TEST(NumberFieldDragChangesValueWithHiddenUnboundedCursor)
{
    Fixture f;
    f32 value = 0.0f;
    NumberField* field = f.Mount(f.context.Create<NumberField>(LocationDesc(), &value));
    const Vec2 start = field->Bounds().Center();

    f.context.HandleMouseMove(start, Modifiers::None);
    f.context.HandleMouseDown(start, MouseButton::Left, Modifiers::None);
    f.context.HandleMouseMove(Vec2{start.x + 50.0f, start.y}, Modifiers::None);
    CE_EXPECT_TRUE(field->IsDragging());
    CE_EXPECT_FALSE(f.host.cursorVisible);
    CE_EXPECT_NEAR(value, 0.5, 1e-5);

    // Relative mode: positions are measured from the anchor, which the host
    // warps the cursor back to after every move.
    const Vec2 anchor = f.context.MousePosition();
    const u32 warpsBefore = f.host.warpCount;
    f.context.HandleMouseMove(Vec2{anchor.x + 30.0f, anchor.y}, Modifiers::None);
    CE_EXPECT_NEAR(value, 0.8, 1e-5);
    CE_EXPECT_TRUE(f.host.warpCount > warpsBefore);
    f.context.HandleMouseMove(Vec2{anchor.x - 100.0f, anchor.y}, Modifiers::None);
    CE_EXPECT_NEAR(value, -0.2, 1e-5);

    f.context.HandleMouseUp(anchor, MouseButton::Left, Modifiers::None);
    CE_EXPECT_FALSE(field->IsDragging());
    CE_EXPECT_TRUE(f.host.cursorVisible);
    CE_EXPECT_FALSE(f.context.IsRelativeMouse());
}

CE_TEST(NumberFieldShiftIsPreciseAndControlSnaps)
{
    Fixture f;
    f32 value = 0.0f;
    NumberField* field = f.Mount(f.context.Create<NumberField>(LocationDesc(), &value));
    const Vec2 start = field->Bounds().Center();

    f.context.HandleMouseDown(start, MouseButton::Left, Modifiers::Shift);
    f.context.HandleMouseMove(Vec2{start.x + 50.0f, start.y}, Modifiers::Shift);
    CE_EXPECT_NEAR(value, 0.05, 1e-5);

    const Vec2 anchor = f.context.MousePosition();
    // Releasing Shift rebases instead of jumping.
    f.context.HandleMouseMove(Vec2{anchor.x + 10.0f, anchor.y}, Modifiers::None);
    CE_EXPECT_NEAR(value, 0.15, 1e-5);
    // Ctrl snaps to whole units.
    f.context.HandleMouseMove(Vec2{anchor.x + 60.0f, anchor.y}, Modifiers::Control);
    CE_EXPECT_NEAR(value, 1.0, 1e-5);
    f.context.HandleMouseUp(anchor, MouseButton::Left, Modifiers::None);
}

CE_TEST(NumberFieldEscapeRestoresOriginalValue)
{
    Fixture f;
    f32 value = 2.0f;
    NumberField* field = f.Mount(f.context.Create<NumberField>(LocationDesc(), &value));
    const Vec2 start = field->Bounds().Center();
    f.context.HandleMouseDown(start, MouseButton::Left, Modifiers::None);
    f.context.HandleMouseMove(Vec2{start.x + 80.0f, start.y}, Modifiers::None);
    CE_EXPECT_TRUE(value > 2.5f);
    f.Key(Key::Escape);
    CE_EXPECT_NEAR(value, 2.0, 1e-6);
    CE_EXPECT_FALSE(field->IsDragging());
    CE_EXPECT_TRUE(f.host.cursorVisible);
    f.context.HandleMouseUp(start, MouseButton::Left, Modifiers::None);
}

CE_TEST(NumberFieldClickTypesExpressionWithUnit)
{
    Fixture f;
    f32 value = 1.0f;
    f32 notified = 0.0f;
    NumberField* field = f.Mount(f.context.Create<NumberField>(LocationDesc(), &value));
    field->SetOnChanged(Callback<f32>([](void* user, f32 v) { *static_cast<f32*>(user) = v; }, &notified));

    f.Click(field->Bounds().Center());
    CE_REQUIRE(field->IsEditing());
    CE_EXPECT_TRUE(f.context.Focused() == field);
    f.Type("2*3 m");
    f.Key(Key::Enter);
    CE_EXPECT_FALSE(field->IsEditing());
    CE_EXPECT_NEAR(value, 6.0, 1e-6);
    CE_EXPECT_NEAR(notified, 6.0, 1e-6);

    f.Click(field->Bounds().Center());
    f.Type("garbage");
    f.Key(Key::Enter);
    CE_EXPECT_NEAR(value, 6.0, 1e-6);

    f.Click(field->Bounds().Center());
    f.Type("9");
    f.Key(Key::Escape);
    CE_EXPECT_NEAR(value, 6.0, 1e-6);
}

CE_TEST(NumberFieldArrowsAndClampStep)
{
    Fixture f;
    f32 value = 0.0f;
    NumberFieldDesc desc = LocationDesc();
    desc.minimum = 0.0;
    desc.maximum = 0.25;
    NumberField* field = f.Mount(f.context.Create<NumberField>(desc, &value));
    const Rect bounds = field->Bounds();
    const Vec2 right{bounds.Right() - 4.0f, bounds.Center().y};
    const Vec2 left{bounds.x + 4.0f, bounds.Center().y};
    f.Click(right);
    CE_EXPECT_NEAR(value, 0.1, 1e-6);
    f.Click(right);
    f.Click(right);
    CE_EXPECT_NEAR(value, 0.25, 1e-6);
    f.Click(left);
    CE_EXPECT_NEAR(value, 0.15, 1e-6);
    CE_EXPECT_FALSE(field->IsEditing());
}

CE_TEST(NumberFieldFormatsLikeBlender)
{
    Fixture f;
    f32 value = 0.0f;
    NumberField* field = f.context.Create<NumberField>(LocationDesc(), &value);
    char text[64];
    field->FormatValue(0.0, true, text, sizeof(text));
    CE_EXPECT_EQ(std::string(text), std::string("0 m"));
    field->FormatValue(1.5, true, text, sizeof(text));
    CE_EXPECT_EQ(std::string(text), std::string("1.5 m"));
    field->FormatValue(-0.00001, true, text, sizeof(text));
    CE_EXPECT_EQ(std::string(text), std::string("0 m"));
    f.context.Destroy(field);
}

CE_TEST(TextFieldEditsCommitsAndCancels)
{
    Fixture f;
    memory::String name(f.allocator, "Cube");
    int commits = 0;
    TextField* field = f.Mount(f.context.Create<TextField>(&name));
    field->SetOnCommit(Callback<>([](void* user) { ++*static_cast<int*>(user); }, &commits));

    f.Click(field->Bounds().Center());
    CE_REQUIRE(field->IsEditing());
    f.Type("Box");  // replaces the selected text
    f.Key(Key::Backspace);
    f.Type("x01");
    f.Key(Key::Enter);
    CE_EXPECT_EQ(std::string(name.CStr()), std::string("Box01"));
    CE_EXPECT_EQ(commits, 1);

    f.Click(field->Bounds().Center());
    f.Type("Discarded");
    f.Key(Key::Escape);
    CE_EXPECT_EQ(std::string(name.CStr()), std::string("Box01"));
    CE_EXPECT_EQ(commits, 1);

    // Clicking elsewhere commits.
    f.Click(field->Bounds().Center());
    f.Key(Key::End);
    f.Type("_A");
    f.Click(Vec2{390.0f, 290.0f});
    CE_EXPECT_EQ(std::string(name.CStr()), std::string("Box01_A"));
    CE_EXPECT_FALSE(field->IsEditing());
}

CE_TEST(TextEditorWordNavigationAndClipboard)
{
    Fixture f;
    TextEditor editor(f.allocator);
    editor.Begin("hello brave world", false);
    Event event;
    event.type = EventType::KeyDown;
    event.key = Key::Left;
    event.modifiers = Modifiers::Control | Modifiers::Shift;
    editor.HandleKey(event, f.context);
    event.key = Key::C;
    event.modifiers = Modifiers::Control;
    editor.HandleKey(event, f.context);
    memory::String clipboard(f.allocator);
    CE_REQUIRE(f.context.GetClipboardText(clipboard));
    CE_EXPECT_EQ(std::string(clipboard.CStr()), std::string("world"));
    event.key = Key::Backspace;
    event.modifiers = Modifiers::None;
    editor.HandleKey(event, f.context);
    CE_EXPECT_EQ(std::string(editor.Text().ToStd()), std::string("hello brave "));
    event.key = Key::V;
    event.modifiers = Modifiers::Control;
    editor.HandleKey(event, f.context);
    CE_EXPECT_EQ(std::string(editor.Text().ToStd()), std::string("hello brave world"));
}

CE_TEST(AreaSplitDragResizesAndClampsToMinimum)
{
    Fixture f;
    auto* split = f.context.Create<AreaSplit>(Orientation::Horizontal, 0.5f);
    split->SetChildren(f.context.Create<Area>(), f.context.Create<Area>());
    f.context.SetRoot(split);
    f.context.Layout();

    const Rect left = split->ChildAt(0)->Bounds();
    const Vec2 gap{left.Right() + 1.0f, 150.0f};
    f.context.HandleMouseMove(gap, Modifiers::None);
    CE_EXPECT_TRUE(f.host.cursor == CursorShape::ResizeHorizontal);
    f.context.HandleMouseDown(gap, MouseButton::Left, Modifiers::None);
    f.context.HandleMouseMove(Vec2{100.0f, 150.0f}, Modifiers::None);
    f.context.HandleMouseUp(Vec2{100.0f, 150.0f}, MouseButton::Left, Modifiers::None);
    f.context.Layout();
    CE_EXPECT_NEAR(split->ChildAt(0)->Bounds().w, 99.0, 2.0);

    f.context.HandleMouseDown(Vec2{split->ChildAt(0)->Bounds().Right() + 1.0f, 150.0f}, MouseButton::Left,
                              Modifiers::None);
    f.context.HandleMouseMove(Vec2{2.0f, 150.0f}, Modifiers::None);
    f.context.HandleMouseUp(Vec2{2.0f, 150.0f}, MouseButton::Left, Modifiers::None);
    f.context.Layout();
    CE_EXPECT_NEAR(split->ChildAt(0)->Bounds().w, 60.0, 0.5);
}

CE_TEST(AreaSplitIgnoresPressesInsideItsAreas)
{
    Fixture f;
    auto* split = f.context.Create<AreaSplit>(Orientation::Horizontal, 0.5f);
    split->SetChildren(f.context.Create<Area>(), f.context.Create<Area>());
    f.context.SetRoot(split);
    f.context.Layout();

    // A press the content does not handle bubbles up to the split; it must not
    // start a resize that snaps the divider to the pointer.
    const f32 before = split->ChildAt(0)->Bounds().w;
    const Vec2 inside{split->ChildAt(0)->Bounds().x + 40.0f, 150.0f};
    f.context.HandleMouseMove(inside, Modifiers::None);
    f.context.HandleMouseDown(inside, MouseButton::Left, Modifiers::None);
    f.context.HandleMouseMove(Vec2{inside.x + 30.0f, 150.0f}, Modifiers::None);
    f.context.HandleMouseUp(Vec2{inside.x + 30.0f, 150.0f}, MouseButton::Left, Modifiers::None);
    f.context.Layout();
    CE_EXPECT_NEAR(split->ChildAt(0)->Bounds().w, before, 0.5);
}

CE_TEST(PanelCollapsesWithAnimation)
{
    Fixture f;
    auto* panel = f.context.Create<Panel>("Transform");
    f32 value = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        auto* row = f.context.Create<PropertyRow>("Location");
        row->AddField(f.context.Create<NumberField>(LocationDesc(), &value));
        panel->Content().AddChild(row);
    }
    f.Mount(panel);
    const f32 openHeight = panel->PreferredHeight(380.0f);
    const f32 headerHeight = f.context.Px(f.context.Metrics().panelHeaderHeight);
    CE_EXPECT_TRUE(openHeight > headerHeight * 2.0f);

    f.Click(Vec2{panel->Bounds().x + 20.0f, panel->Bounds().y + 5.0f});
    CE_EXPECT_FALSE(panel->IsOpen());
    f.host.Advance(0.05);
    f.context.Update();
    const f32 midway = panel->PreferredHeight(380.0f);
    CE_EXPECT_TRUE(midway < openHeight && midway > headerHeight);
    f.Settle();
    CE_EXPECT_NEAR(panel->PreferredHeight(380.0f), headerHeight, 0.5);
    CE_EXPECT_FALSE(f.context.IsAnimating());
}

CE_TEST(TreeViewSelectsAndCollapses)
{
    Fixture f;
    auto* tree = f.context.Create<TreeView>();
    tree->AddNode("Scene Collection", Icon::Scene, Color{}, 0, 1, false, false);
    tree->AddNode("Collection", Icon::Collection, Color{}, 1, 2, false, false);
    tree->AddNode("Cube", Icon::ObjectMesh, Color{}, 2, 3, false, false);
    tree->AddNode("Camera", Icon::ObjectCamera, Color{}, 2, 4, false, false);
    u64 selected = 0;
    tree->SetOnSelect(Callback<u64, Modifiers>([](void* user, u64 id, Modifiers) { *static_cast<u64*>(user) = id; },
                                               &selected));
    f.Mount(tree);
    CE_EXPECT_EQ(tree->VisibleRowCount(), usize{4});

    const f32 row = f.context.Px(f.context.Metrics().treeRowHeight);
    const Rect bounds = tree->Bounds();
    f.Click(Vec2{bounds.x + 120.0f, bounds.y + 2.0f + row * 2.5f});
    CE_EXPECT_EQ(selected, u64{3});

    // Clicking the disclosure triangle of "Collection" hides its children.
    const f32 indent = f.context.Px(f.context.Metrics().treeIndent);
    f.Click(Vec2{bounds.x + 4.0f + indent + row * 0.5f, bounds.y + 2.0f + row * 1.5f});
    f.context.Layout();
    CE_EXPECT_EQ(tree->VisibleRowCount(), usize{2});
    CE_EXPECT_EQ(selected, u64{3});
}

CE_TEST(MenuBarRunsActionsAfterClosing)
{
    Fixture f;
    auto* bar = f.context.Create<MenuBar>();
    int runs = 0;
    PopupMenu* file = bar->AddMenu("File");
    file->AddItem("Quit", Callback<>([](void* user) { ++*static_cast<int*>(user); }, &runs), "Ctrl Q");
    file->AddItem("Disabled", Callback<>(), {}, Icon::None, false);
    auto* row = f.context.Create<Row>();
    row->AddChild(bar);
    row->AddSpacer();
    f.Mount(row);

    f.Click(Vec2{bar->Bounds().x + 10.0f, bar->Bounds().Center().y});
    CE_REQUIRE(file->IsOpen());
    f.context.Layout();
    const Rect menu = file->Bounds();
    f.Click(Vec2{menu.x + 30.0f, menu.y + 4.0f + f.context.Px(11.0f)});
    CE_EXPECT_FALSE(file->IsOpen());
    CE_EXPECT_EQ(runs, 0);  // deferred to the next Update
    f.context.Update();
    CE_EXPECT_EQ(runs, 1);

    // A click outside closes the menu and is consumed.
    f.Click(Vec2{bar->Bounds().x + 10.0f, bar->Bounds().Center().y});
    CE_REQUIRE(file->IsOpen());
    f.Click(Vec2{390.0f, 290.0f});
    CE_EXPECT_FALSE(file->IsOpen());
    f.context.Update();
    CE_EXPECT_EQ(runs, 1);
}

CE_TEST(DestroyingFocusedWidgetIsSafe)
{
    Fixture f;
    f32 value = 0.0f;
    auto* stack = f.context.Create<Stack>(0.0f, 10.0f);
    auto* field = f.context.Create<NumberField>(LocationDesc(), &value);
    stack->AddChild(field);
    f.context.SetRoot(stack);
    f.context.Layout();
    f.Click(field->Bounds().Center());
    CE_REQUIRE(f.context.Focused() == field);
    stack->DestroyChildren();
    CE_EXPECT_TRUE(f.context.Focused() == nullptr);
    CE_EXPECT_TRUE(f.context.Hovered() == nullptr);
    f.Type("1");
    f.Key(Key::Enter);
}

CE_TEST(ThemeLerpBlendsColorsAndMetrics)
{
    const Theme ember = Theme::Ember();
    const Theme classic = Theme::Classic();
    const Theme half = Theme::Lerp(ember, classic, 0.5f);
    CE_EXPECT_NEAR(half.metrics.areaRadius, (ember.metrics.areaRadius + classic.metrics.areaRadius) * 0.5f, 1e-4);
    CE_EXPECT_NEAR(half.colors.accent.r, (ember.colors.accent.r + classic.colors.accent.r) * 0.5, 1.0);
    const Theme end = Theme::Lerp(ember, classic, 1.0f);
    CE_EXPECT_TRUE(end.colors.accent == classic.colors.accent);
}

CE_TEST(ContextCrossFadesThemes)
{
    Fixture f;
    f.context.SetTheme(Theme::Classic(), true);
    CE_EXPECT_TRUE(f.context.IsAnimating());
    f.host.Advance(0.2);
    f.context.Update();
    const Color mid = f.context.Colors().accent;
    CE_EXPECT_FALSE(mid == Theme::Ember().colors.accent);
    CE_EXPECT_FALSE(mid == Theme::Classic().colors.accent);
    f.Settle();
    CE_EXPECT_TRUE(f.context.Colors().accent == Theme::Classic().colors.accent);
    CE_EXPECT_FALSE(f.context.IsAnimating());
}

CE_TEST(TabBarPillSlidesToTheActiveTab)
{
    Fixture f;
    auto* tabs = f.context.Create<TabBar>();
    tabs->AddTab("Layout");
    tabs->AddTab("Modeling");
    tabs->AddTab("Overview");
    usize changed = 99;
    tabs->SetOnChanged(Callback<usize>([](void* user, usize index) { *static_cast<usize*>(user) = index; }, &changed));
    auto* row = f.context.Create<Row>();
    row->AddChild(tabs);
    row->AddSpacer();
    f.Mount(row);
    const Rect bounds = tabs->Bounds();
    f.Click(Vec2{bounds.Right() - 10.0f, bounds.Center().y});
    CE_EXPECT_EQ(changed, usize{2});
    CE_EXPECT_EQ(tabs->Active(), usize{2});
    f.context.Layout();
    CE_EXPECT_TRUE(f.context.IsAnimating());
    f.Settle();
    CE_EXPECT_FALSE(f.context.IsAnimating());
}

CE_TEST(CheckboxAnimatesItsCheckmark)
{
    Fixture f;
    bool value = false;
    auto* box = f.Mount(f.context.Create<Checkbox>("Viewports", &value));
    f.Click(box->Bounds().Center());
    CE_EXPECT_TRUE(value);
    CE_EXPECT_TRUE(f.context.IsAnimating());
    f.Settle();
    CE_EXPECT_FALSE(f.context.IsAnimating());
    value = false;  // changed elsewhere: snaps without animating
    f.context.Layout();
    f.context.Update();
    CE_EXPECT_FALSE(f.context.IsAnimating());
}

CE_TEST(PopupMenuOpensWithAnimationAndStaysClickable)
{
    Fixture f;
    auto* bar = f.context.Create<MenuBar>();
    int runs = 0;
    PopupMenu* file = bar->AddMenu("File");
    file->AddItem("Quit", Callback<>([](void* user) { ++*static_cast<int*>(user); }, &runs));
    auto* row = f.context.Create<Row>();
    row->AddChild(bar);
    row->AddSpacer();
    f.Mount(row);
    f.Click(Vec2{bar->Bounds().x + 10.0f, bar->Bounds().Center().y});
    CE_REQUIRE(file->IsOpen());
    CE_EXPECT_TRUE(f.context.IsAnimating());
    // Hit testing uses the final layout even while the menu animates in.
    f.context.Layout();
    const Rect menu = file->Bounds();
    f.Click(Vec2{menu.x + 30.0f, menu.y + f.context.Px(f.context.Metrics().menuPadding) + 6.0f});
    f.context.Update();
    CE_EXPECT_EQ(runs, 1);
}

CE_TEST(IdleContextNeedsNoFrames)
{
    Fixture f;
    f32 value = 0.0f;
    f.Mount(f.context.Create<NumberField>(LocationDesc(), &value));
    f.context.FramePresented();
    f.context.Update();
    CE_EXPECT_FALSE(f.context.NeedsFrame());
    CE_EXPECT_TRUE(f.context.SecondsUntilWake() < 0.0);
}

#endif
