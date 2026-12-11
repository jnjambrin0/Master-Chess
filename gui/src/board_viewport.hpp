#ifndef GUI_BOARD_VIEWPORT_HPP
#define GUI_BOARD_VIEWPORT_HPP

#include <QWidget>
#include <array>
#include <eng/types.hpp>
class QLabel;

class BoardWidget;
class EvaluationBarWidget;
class QResizeEvent;

// Keeps the evaluation bar adjacent to the square board, including wide windows.
class BoardViewport final : public QWidget {
  public:
    explicit BoardViewport(QWidget* parent = nullptr);
    [[nodiscard]] BoardWidget* board() const noexcept { return board_; }
    [[nodiscard]] EvaluationBarWidget* evaluation_bar() const noexcept { return evaluation_bar_; }

    void show_players();
    void set_player(bool bottom, eng::Color color, const QString& name, const QString& clock,
                    const QString& turn);
    void show_evaluation(bool visible);

  protected:
    bool event(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

  private:
    struct Player {
        QWidget* row{};
        QLabel* icon{};
        QLabel* name{};
        QLabel* turn{};
        QLabel* clock{};
        eng::Color color{eng::Color::None};
        QString full_name;
    };
    void arrange();
    void refresh_player(Player& player);
    std::array<Player, 2> players_{};
    bool show_bar_{true};
    BoardWidget* board_;
    EvaluationBarWidget* evaluation_bar_;
};

#endif // GUI_BOARD_VIEWPORT_HPP
