#pragma once

#include <Tempest/Button>
#include <Tempest/Label>
#include <Tempest/LineEdit>
#include <Tempest/Timer>

#include <memory>
#include <string>

class EditableComboBox : public Tempest::Widget {
  public:
    struct Entry {
      std::string_view value;
      std::string_view name;
      };

    class DataDelegate {
      public:
        virtual ~DataDelegate() = default;
        virtual size_t size() const { return 0; }
        virtual Entry  at(size_t index) const { return {}; }
      };


    explicit EditableComboBox(std::string_view label);
    ~EditableComboBox() override;

    void             setDelegate(std::unique_ptr<DataDelegate> data);
    void             setValue(std::string_view value);
    std::string_view value() const;

    Tempest::Signal<void(std::string_view)> onCommit;

  private:
    struct TextField final : Tempest::LineEdit {
      explicit TextField(EditableComboBox& owner) : owner(owner) {}
      void keyDownEvent(Tempest::KeyEvent& e) override;
      void keyRepeatEvent(Tempest::KeyEvent& e) override;
      void focusEvent(Tempest::FocusEvent& e) override;

      EditableComboBox& owner;
      };

    struct DropButton final : Tempest::Button {
      void setOpen(bool value);
      void paintEvent(Tempest::PaintEvent& e) override;

      bool open = false;
      };

    class Popup;
    struct Results;

    void toggle();
    void filter(const Tempest::TextModel& text);
    void show(bool filtering);
    void close();
    void releasePopup();
    void cancel();
    void commit(std::string value);

    Tempest::Label                label;
    Tempest::Widget               field;
    TextField                     edit{*this};
    DropButton                    arrow;
    std::unique_ptr<DataDelegate> data = std::make_unique<DataDelegate>();
    std::string                   assigned;
    std::unique_ptr<Popup>        popup;
    Tempest::Timer                popupCleanup;
    };
