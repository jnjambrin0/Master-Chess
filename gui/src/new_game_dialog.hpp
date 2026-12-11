#ifndef GUI_NEW_GAME_DIALOG_HPP
#define GUI_NEW_GAME_DIALOG_HPP

#include "game_session.hpp"

#include <QDialog>

class QComboBox;
class QSpinBox;

class NewGameDialog final : public QDialog {
    Q_OBJECT

  public:
    explicit NewGameDialog(NewGameConfig config, QWidget* parent = nullptr);

    [[nodiscard]] NewGameConfig config() const;

  protected:
    void changeEvent(QEvent* event) override;

  private:
    void update_time_controls();

    QComboBox* mode_combo_{nullptr};
    QComboBox* color_combo_{nullptr};
    QComboBox* time_preset_combo_{nullptr};
    QSpinBox* minutes_spin_{nullptr};
    QSpinBox* increment_spin_{nullptr};
};

#endif // GUI_NEW_GAME_DIALOG_HPP
