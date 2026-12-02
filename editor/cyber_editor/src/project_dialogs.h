#pragma once

#include <cyber/editor/project.h>
#include <cyber/memory/dynamic_array.h>
#include <cyber/memory/string.h>
#include <cyber/widgets/animation.h>
#include <cyber/widgets/callback.h>
#include <cyber/widgets/containers.h>
#include <cyber/widgets/controls.h>
#include <cyber/widgets/fields.h>
#include <cyber/widgets/widget.h>

// The project dialogs (Flow design Phase 1): Save Changes, New Project / Save
// As, and Open Project. Each is a modal card over the editor, drawn like the
// Preferences window: it dims the editor and takes every press until closed.
// Dialogs report the user's answer through a callback and never act on the
// project themselves; the shell does.

namespace cyber::editor
{

using cyber::core::f32;
using cyber::core::f64;
using cyber::core::u8;

class ModalDialog : public widgets::Widget
{
public:
    [[nodiscard]] widgets::Widget* HitTest(widgets::Vec2 point) noexcept override;
    void Paint(widgets::DrawList& list) noexcept override;
    bool OnEvent(const widgets::Event& event) noexcept override;
    bool Tick(f64 deltaSeconds) noexcept override;

protected:
    // `width` and `height` are logical pixels; the card shrinks to fit small
    // windows.
    ModalDialog(widgets::Context& context, memory::StringView title, f32 width, f32 height) noexcept;

    // The card's content, between the title and the buttons.
    [[nodiscard]] widgets::Stack* Body() const noexcept
    {
        return m_body;
    }

    // Adds a footer button; buttons sit at the right in the order added. The
    // primary one answers Enter and is outlined in the accent colour.
    widgets::Button* AddButton(memory::StringView text, widgets::Callback<> onClick, bool primary) noexcept;

    // A widget that fills the whole body area instead of the stacked body
    // (a scrolling list). The dialog owns it.
    void SetFill(widgets::Widget* fill) noexcept;

    // Esc, and a press on the dimmed backdrop.
    virtual void Cancel() noexcept = 0;
    // Enter (when no text field is being edited).
    virtual void Accept() noexcept;

    void OnArrange() noexcept override;

private:
    [[nodiscard]] widgets::Rect CardRect() const noexcept;

    memory::String m_title;
    f32 m_width;
    f32 m_height;
    widgets::Stack* m_body = nullptr;
    widgets::Widget* m_fill = nullptr;
    widgets::Button* m_buttons[4]{};
    usize m_buttonCount = 0;
    widgets::Button* m_primary = nullptr;
    widgets::Callback<> m_primaryAction;
    widgets::Timeline m_open;
};

// "Save changes to <project> before <action>?" Save, Don't Save, Cancel.
enum class SaveChoice : u8
{
    Save = 0,
    DontSave,
    Cancel,
};

class SaveChangesDialog final : public ModalDialog
{
public:
    SaveChangesDialog(widgets::Context& context, memory::StringView projectName, memory::StringView action,
                      widgets::Callback<SaveChoice> onChoice) noexcept;

protected:
    void Cancel() noexcept override;
    void Accept() noexcept override;

private:
    void ChooseSave() noexcept;
    void ChooseDontSave() noexcept;
    void Choose(SaveChoice choice) noexcept;

    widgets::Callback<SaveChoice> m_onChoice;
    bool m_answered = false;
};

// Asks for a project name (New Project, Save As). The name is checked as it
// is typed: valid for a folder, and not already a project in the folder.
class ProjectNameDialog final : public ModalDialog
{
public:
    // `onAccept` receives the dialog; read the name with Name().
    ProjectNameDialog(widgets::Context& context, memory::StringView title, memory::StringView acceptText,
                      memory::StringView projectsDirectory, memory::StringView suggestedName,
                      widgets::Callback<> onAccept, widgets::Callback<> onCancel) noexcept;

    [[nodiscard]] memory::StringView Name() const noexcept
    {
        return m_name.View();
    }

    // Puts the keyboard in the name field (call once the dialog is shown).
    void FocusName() noexcept;

protected:
    void Cancel() noexcept override;
    void Accept() noexcept override;

private:
    void Validate() noexcept;
    void OnNameCommitted() noexcept;

    memory::String m_name;
    memory::String m_directory;
    widgets::TextField* m_field = nullptr;
    widgets::Label* m_problem = nullptr;
    widgets::Button* m_accept = nullptr;
    widgets::Callback<> m_onAccept;
    widgets::Callback<> m_onCancel;
    bool m_valid = false;
    bool m_answered = false;
};

// Lists the projects in the projects folder, newest first, and offers a
// file browser for projects elsewhere.
class OpenProjectDialog final : public ModalDialog
{
public:
    OpenProjectDialog(widgets::Context& context, memory::StringView projectsDirectory,
                      widgets::Callback<> onChosen, widgets::Callback<> onBrowse,
                      widgets::Callback<> onCancel) noexcept;

    // The chosen project's folder (valid in onChosen).
    [[nodiscard]] memory::StringView ChosenFolder() const noexcept
    {
        return m_chosen.View();
    }

protected:
    void Cancel() noexcept override;

private:
    // One row per project. Rows remember their index for the click.
    class Row final : public widgets::Button
    {
    public:
        Row(widgets::Context& context, OpenProjectDialog& owner, usize index, memory::StringView name,
            memory::StringView detail) noexcept;
        void Paint(widgets::DrawList& list) noexcept override;
        [[nodiscard]] f32 PreferredHeight(f32 width) noexcept override;

    private:
        void Clicked() noexcept;

        OpenProjectDialog& m_owner;
        usize m_index;
        memory::String m_name;
        memory::String m_detail;
    };

    void Choose(usize index) noexcept;
    void Browse() noexcept;

    memory::DynamicArray<ProjectListing> m_projects;
    memory::String m_chosen;
    widgets::Callback<> m_onChosen;
    widgets::Callback<> m_onBrowse;
    widgets::Callback<> m_onCancel;
    bool m_answered = false;
};

}  // namespace cyber::editor
