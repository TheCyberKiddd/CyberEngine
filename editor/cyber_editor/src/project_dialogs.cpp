#include "project_dialogs.h"

#include <cyber/platform/filesystem.h>
#include <cyber/widgets/context.h>
#include <cyber/widgets/font.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace cyber::editor
{
namespace
{

constexpr f32 kTitleHeight = 46.0f;
constexpr f32 kFooterHeight = 52.0f;

// "Saved today 14:05", "Saved 3 Dec 2026" from a FILETIME.
void FormatSaved(u64 fileTime, char* out, usize capacity) noexcept
{
    if (fileTime == 0)
    {
        std::snprintf(out, capacity, "Never saved");
        return;
    }
    // FILETIME counts 100 ns from 1601; Unix time counts seconds from 1970.
    const long long unixSeconds = static_cast<long long>(fileTime / 10000000ull) - 11644473600ll;
    const std::time_t saved = static_cast<std::time_t>(unixSeconds);
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    std::tm today{};
    if (localtime_s(&local, &saved) != 0 || localtime_s(&today, &now) != 0)
    {
        std::snprintf(out, capacity, "Saved");
        return;
    }
    static const char* const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    if (local.tm_year == today.tm_year && local.tm_yday == today.tm_yday)
    {
        std::snprintf(out, capacity, "Saved today %02d:%02d", local.tm_hour, local.tm_min);
    }
    else
    {
        std::snprintf(out, capacity, "Saved %d %s %d", local.tm_mday, months[local.tm_mon % 12],
                      local.tm_year + 1900);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// ModalDialog

ModalDialog::ModalDialog(widgets::Context& context, memory::StringView title, f32 width, f32 height) noexcept
    : Widget(context), m_title(context.Allocator(), title), m_width(width), m_height(height)
{
    m_hitTestSelf = true;
    m_body = context.Create<widgets::Stack>(8.0f, 0.0f);
    if (m_body != nullptr)
    {
        m_body->SetPadding(18.0f, 4.0f, 18.0f, 4.0f);
        AddChild(m_body);
    }
    m_open.Start(0.2f);
    context.StartAnimation(this);
}

widgets::Button* ModalDialog::AddButton(memory::StringView text, widgets::Callback<> onClick, bool primary) noexcept
{
    if (m_buttonCount >= sizeof(m_buttons) / sizeof(m_buttons[0]))
    {
        return nullptr;
    }
    auto* button = m_context.Create<widgets::Button>(text);
    if (button == nullptr)
    {
        return nullptr;
    }
    button->SetOnClick(onClick);
    if (!AddChild(button))
    {
        m_context.Destroy(button);
        return nullptr;
    }
    m_buttons[m_buttonCount++] = button;
    if (primary)
    {
        m_primary = button;
        m_primaryAction = onClick;
    }
    return button;
}

void ModalDialog::SetFill(widgets::Widget* fill) noexcept
{
    if (fill != nullptr && AddChild(fill))
    {
        m_fill = fill;
    }
    else if (fill != nullptr)
    {
        m_context.Destroy(fill);
    }
}

void ModalDialog::Accept() noexcept
{
    // As if the primary button were clicked.
    if (m_primary != nullptr && m_primary->IsEnabled())
    {
        m_primaryAction();
    }
}

widgets::Rect ModalDialog::CardRect() const noexcept
{
    const f32 margin = m_context.Px(24.0f);
    const f32 width = std::min(m_context.Px(m_width), m_bounds.w - margin * 2.0f);
    const f32 height = std::min(m_context.Px(m_height), m_bounds.h - margin * 2.0f);
    const f32 rise = std::round((1.0f - widgets::EaseOutCubic(m_open.progress)) * m_context.Px(12.0f));
    return widgets::Rect{std::round(m_bounds.x + (m_bounds.w - width) * 0.5f),
                         std::round(m_bounds.y + (m_bounds.h - height) * 0.5f) + rise, width, height};
}

void ModalDialog::OnArrange() noexcept
{
    const widgets::Rect card = CardRect();
    const f32 title = m_context.Px(kTitleHeight);
    const f32 footer = m_context.Px(kFooterHeight);
    const widgets::Rect body{card.x, card.y + title, card.w, std::max(0.0f, card.h - title - footer)};
    if (m_body != nullptr)
    {
        m_body->Arrange(body);
    }
    if (m_fill != nullptr)
    {
        const f32 inset = m_context.Px(14.0f);
        m_fill->Arrange(widgets::Rect{body.x + inset, body.y, std::max(0.0f, body.w - inset * 2.0f), body.h});
    }
    // Buttons right-aligned, in the order they were added.
    const f32 pad = m_context.Px(16.0f);
    const f32 gap = m_context.Px(8.0f);
    const f32 height = m_context.Px(m_context.Metrics().widgetHeight + 4.0f);
    f32 total = 0.0f;
    for (usize i = 0; i < m_buttonCount; ++i)
    {
        total += std::max(m_buttons[i]->PreferredWidth() + m_context.Px(24.0f), m_context.Px(92.0f));
    }
    total += gap * static_cast<f32>(m_buttonCount > 0 ? m_buttonCount - 1 : 0);
    f32 x = card.Right() - pad - total;
    const f32 y = std::round(card.Bottom() - (footer + height) * 0.5f);
    for (usize i = 0; i < m_buttonCount; ++i)
    {
        const f32 width = std::max(m_buttons[i]->PreferredWidth() + m_context.Px(24.0f), m_context.Px(92.0f));
        m_buttons[i]->Arrange(widgets::Rect{std::round(x), y, std::round(width), height});
        x += width + gap;
    }
}

widgets::Widget* ModalDialog::HitTest(widgets::Vec2 point) noexcept
{
    if (!m_visible)
    {
        return nullptr;
    }
    for (usize i = 0; i < m_buttonCount; ++i)
    {
        if (widgets::Widget* hit = m_buttons[i]->HitTest(point))
        {
            return hit;
        }
    }
    widgets::Widget* areas[] = {m_fill, m_body};
    for (widgets::Widget* area : areas)
    {
        if (area != nullptr)
        {
            if (widgets::Widget* hit = area->HitTest(point))
            {
                return hit;
            }
        }
    }
    return this;
}

void ModalDialog::Paint(widgets::DrawList& list) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    const f32 fade = widgets::EaseOutCubic(m_open.progress);
    list.FillRect(m_bounds, widgets::Color{0, 0, 0, static_cast<u8>(110.0f * fade)});
    list.PushOpacity(fade);
    const widgets::Rect card = CardRect();
    const f32 radius = m_context.Px(m_context.Metrics().panelRadius + 2.0f);
    const widgets::CornerRadii radii = widgets::CornerRadii::All(radius);
    list.FillShadow(widgets::Rect{card.x, card.y + m_context.Px(6.0f), card.w, card.h}, radius, m_context.Px(26.0f),
                    colors.shadow);
    list.FillRoundRect(card, radii, colors.areaHeader);
    const f32 pad = m_context.Px(18.0f);
    m_context.BoldFont().DrawTextInRect(list, widgets::Rect{card.x + pad, card.y, card.w - pad * 2.0f,
                                                            m_context.Px(kTitleHeight)},
                                        m_title.View(), colors.text);
    PaintChildren(list);
    if (m_primary != nullptr && m_primary->IsEnabled())
    {
        const widgets::Rect b = m_primary->Bounds();
        const f32 grow = m_context.Px(2.0f);
        list.StrokeRoundRect(widgets::Rect{b.x - grow, b.y - grow, b.w + grow * 2.0f, b.h + grow * 2.0f},
                             widgets::CornerRadii::All(m_context.Px(m_context.Metrics().widgetRadius + 2.0f)),
                             std::max(1.0f, m_context.Px(1.5f)), colors.accent);
    }
    list.StrokeRoundRect(card, radii, 1.0f, colors.areaOutline);
    list.PopOpacity();
}

bool ModalDialog::OnEvent(const widgets::Event& event) noexcept
{
    if (event.type == widgets::EventType::KeyDown)
    {
        if (event.key == widgets::Key::Escape)
        {
            Cancel();
            return true;
        }
        if (event.key == widgets::Key::Enter || event.key == widgets::Key::NumpadEnter)
        {
            Accept();
            return true;
        }
        // Everything else stays inside the dialog: no editor shortcuts
        // while it is up.
        return true;
    }
    if (event.type == widgets::EventType::MouseDown)
    {
        if (!CardRect().Contains(event.position))
        {
            Cancel();
        }
        return true;
    }
    return event.type == widgets::EventType::MouseUp || event.type == widgets::EventType::MouseWheel;
}

bool ModalDialog::Tick(f64 deltaSeconds) noexcept
{
    const bool opening = m_open.Tick(deltaSeconds);
    RequestRedraw();
    return opening;
}

// ---------------------------------------------------------------------------
// SaveChangesDialog

SaveChangesDialog::SaveChangesDialog(widgets::Context& context, memory::StringView projectName,
                                     memory::StringView action, widgets::Callback<SaveChoice> onChoice) noexcept
    : ModalDialog(context, "Save changes?", 460.0f, 168.0f), m_onChoice(onChoice)
{
    char text[320];
    std::snprintf(text, sizeof(text), "\"%.*s\" has unsaved changes. Save them before %.*s?",
                  static_cast<int>(projectName.Size()), projectName.Data(), static_cast<int>(action.Size()),
                  action.Data());
    if (auto* message = context.Create<widgets::Label>(text))
    {
        Body()->AddChild(message);
    }
    if (auto* note = context.Create<widgets::Label>("Changes you don't save are lost.", widgets::TextAlign::Left,
                                                     widgets::LabelStyle::Dim))
    {
        Body()->AddChild(note);
    }
    AddButton("Save", widgets::Callback<>::Bind<&SaveChangesDialog::ChooseSave>(this), true);
    AddButton("Don't Save", widgets::Callback<>::Bind<&SaveChangesDialog::ChooseDontSave>(this), false);
    AddButton("Cancel", widgets::Callback<>::Bind<&SaveChangesDialog::Cancel>(this), false);
}

void SaveChangesDialog::Choose(SaveChoice choice) noexcept
{
    // One answer only, even if a key and a click arrive together.
    if (m_answered)
    {
        return;
    }
    m_answered = true;
    m_onChoice(choice);
}

void SaveChangesDialog::ChooseSave() noexcept
{
    Choose(SaveChoice::Save);
}

void SaveChangesDialog::ChooseDontSave() noexcept
{
    Choose(SaveChoice::DontSave);
}

void SaveChangesDialog::Cancel() noexcept
{
    Choose(SaveChoice::Cancel);
}

void SaveChangesDialog::Accept() noexcept
{
    Choose(SaveChoice::Save);
}

// ---------------------------------------------------------------------------
// ProjectNameDialog

ProjectNameDialog::ProjectNameDialog(widgets::Context& context, memory::StringView title,
                                     memory::StringView acceptText, memory::StringView projectsDirectory,
                                     memory::StringView suggestedName, widgets::Callback<> onAccept,
                                     widgets::Callback<> onCancel) noexcept
    : ModalDialog(context, title, 500.0f, 232.0f), m_name(context.Allocator(), suggestedName),
      m_directory(context.Allocator(), projectsDirectory), m_onAccept(onAccept), m_onCancel(onCancel)
{
    if (auto* label = context.Create<widgets::Label>("Project name"))
    {
        Body()->AddChild(label);
    }
    m_field = context.Create<widgets::TextField>(&m_name, "My Game");
    if (m_field != nullptr)
    {
        m_field->SetLive(true);
        m_field->SetOnEdited(widgets::Callback<>::Bind<&ProjectNameDialog::Validate>(this));
        m_field->SetOnCommit(widgets::Callback<>::Bind<&ProjectNameDialog::OnNameCommitted>(this));
        Body()->AddChild(m_field);
    }
    m_problem = context.Create<widgets::Label>("", widgets::TextAlign::Left, widgets::LabelStyle::Small);
    if (m_problem != nullptr)
    {
        Body()->AddChild(m_problem);
    }
    char location[600];
    std::snprintf(location, sizeof(location), "Saved in %.*s", static_cast<int>(projectsDirectory.Size()),
                  projectsDirectory.Data());
    if (auto* where = context.Create<widgets::Label>(location, widgets::TextAlign::Left, widgets::LabelStyle::Dim))
    {
        Body()->AddChild(where);
    }
    m_accept = AddButton(acceptText, widgets::Callback<>::Bind<&ProjectNameDialog::Accept>(this), true);
    AddButton("Cancel", widgets::Callback<>::Bind<&ProjectNameDialog::Cancel>(this), false);
    Validate();
}

void ProjectNameDialog::FocusName() noexcept
{
    if (m_field != nullptr)
    {
        m_field->StartEditing();
    }
}

void ProjectNameDialog::Validate() noexcept
{
    char reason[128] = {};
    m_valid = IsValidProjectName(m_name.View(), reason, sizeof(reason));
    if (m_valid)
    {
        memory::String folder(m_context.Allocator());
        if (folder.TryAssign(m_directory.View()) && folder.TryAppend('\\') && folder.TryAppend(m_name.View()) &&
            platform::Exists(folder.CStr()))
        {
            m_valid = false;
            std::snprintf(reason, sizeof(reason), "A project with this name already exists");
        }
    }
    if (m_problem != nullptr)
    {
        m_problem->SetText(m_valid ? memory::StringView() : memory::StringView(reason));
    }
    if (m_accept != nullptr)
    {
        m_accept->SetEnabled(m_valid);
    }
    RequestRedraw();
}

void ProjectNameDialog::OnNameCommitted() noexcept
{
    // Enter in the field: the field has ended its edit; accept if valid.
    Validate();
    if (m_valid)
    {
        Accept();
    }
}

void ProjectNameDialog::Accept() noexcept
{
    if (m_field != nullptr && m_field->IsEditing())
    {
        // Commits, which calls OnNameCommitted and so Accept again.
        m_field->CommitEditing();
        return;
    }
    Validate();
    if (!m_valid || m_answered)
    {
        return;
    }
    m_answered = true;
    m_onAccept();
}

void ProjectNameDialog::Cancel() noexcept
{
    if (m_answered)
    {
        return;
    }
    m_answered = true;
    m_onCancel();
}

// ---------------------------------------------------------------------------
// OpenProjectDialog

OpenProjectDialog::Row::Row(widgets::Context& context, OpenProjectDialog& owner, usize index,
                            memory::StringView name, memory::StringView detail) noexcept
    : Button(context, "", widgets::Icon::None, widgets::ButtonStyle::Flat), m_owner(owner), m_index(index),
      m_name(context.Allocator(), name), m_detail(context.Allocator(), detail)
{
    SetOnClick(widgets::Callback<>::Bind<&Row::Clicked>(this));
}

f32 OpenProjectDialog::Row::PreferredHeight(f32 width) noexcept
{
    (void)width;
    return m_context.Px(40.0f);
}

void OpenProjectDialog::Row::Paint(widgets::DrawList& list) noexcept
{
    const widgets::ThemeColors& colors = m_context.Colors();
    if (IsHovered())
    {
        list.FillRoundRect(m_bounds, widgets::CornerRadii::All(m_context.Px(m_context.Metrics().widgetRadius)),
                           colors.rowHover);
    }
    const f32 pad = m_context.Px(10.0f);
    const f32 half = m_bounds.h * 0.5f;
    m_context.UiFont().DrawTextInRect(list, widgets::Rect{m_bounds.x + pad, m_bounds.y + m_context.Px(2.0f),
                                                          m_bounds.w - pad * 2.0f, half},
                                      m_name.View(), colors.text);
    m_context.SmallFont().DrawTextInRect(list, widgets::Rect{m_bounds.x + pad, m_bounds.y + half - m_context.Px(1.0f),
                                                             m_bounds.w - pad * 2.0f, half},
                                         m_detail.View(), colors.textDim);
}

void OpenProjectDialog::Row::Clicked() noexcept
{
    m_owner.Choose(m_index);
}

OpenProjectDialog::OpenProjectDialog(widgets::Context& context, memory::StringView projectsDirectory,
                                     widgets::Callback<> onChosen, widgets::Callback<> onBrowse,
                                     widgets::Callback<> onCancel) noexcept
    : ModalDialog(context, "Open Project", 560.0f, 440.0f), m_projects(context.Allocator()),
      m_chosen(context.Allocator()), m_onChosen(onChosen), m_onBrowse(onBrowse), m_onCancel(onCancel)
{
    (void)ListProjects(projectsDirectory, context.Allocator(), m_projects);
    auto* scroll = context.Create<widgets::ScrollView>();
    auto* list = context.Create<widgets::Stack>(2.0f, 0.0f);
    if (scroll != nullptr && list != nullptr)
    {
        scroll->SetBackground(context.Colors().propertiesBackground);
        for (usize i = 0; i < m_projects.Size(); ++i)
        {
            char detail[700];
            char saved[64];
            FormatSaved(m_projects[i].lastSaved, saved, sizeof(saved));
            std::snprintf(detail, sizeof(detail), "%s  \xC2\xB7  %s", saved, m_projects[i].folder.CStr());
            if (auto* row = context.Create<Row>(*this, i, m_projects[i].name.View(), detail))
            {
                list->AddChild(row);
            }
        }
        if (m_projects.Empty())
        {
            if (auto* empty = context.Create<widgets::Label>("No projects yet. Use File > New Project to make one.",
                                                             widgets::TextAlign::Center, widgets::LabelStyle::Dim))
            {
                list->AddChild(empty);
            }
        }
        list->SetPadding(6.0f, 6.0f, 6.0f, 6.0f);
        scroll->SetContent(list);
        SetFill(scroll);
    }
    else
    {
        context.Destroy(scroll);
        context.Destroy(list);
    }
    AddButton("Browse\xE2\x80\xA6", widgets::Callback<>::Bind<&OpenProjectDialog::Browse>(this), false);
    AddButton("Cancel", widgets::Callback<>::Bind<&OpenProjectDialog::Cancel>(this), false);
}

void OpenProjectDialog::Choose(usize index) noexcept
{
    if (m_answered || index >= m_projects.Size())
    {
        return;
    }
    m_answered = true;
    (void)m_chosen.TryAssign(m_projects[index].folder.View());
    m_onChosen();
}

void OpenProjectDialog::Browse() noexcept
{
    if (m_answered)
    {
        return;
    }
    m_answered = true;
    m_onBrowse();
}

void OpenProjectDialog::Cancel() noexcept
{
    if (m_answered)
    {
        return;
    }
    m_answered = true;
    m_onCancel();
}

}  // namespace cyber::editor
