#ifndef GUI_EVALUATION_BAR_WIDGET_HPP
#define GUI_EVALUATION_BAR_WIDGET_HPP

#include "evaluation_display.hpp"

#include <QWidget>

class EvaluationBarWidget final : public QWidget {
    Q_OBJECT

  public:
    explicit EvaluationBarWidget(QWidget* parent = nullptr);
    ~EvaluationBarWidget() override = default;
    EvaluationBarWidget(const EvaluationBarWidget&) = delete;
    EvaluationBarWidget& operator=(const EvaluationBarWidget&) = delete;
    EvaluationBarWidget(EvaluationBarWidget&&) = delete;
    EvaluationBarWidget& operator=(EvaluationBarWidget&&) = delete;

    void reset_to_neutral();
    void set_evaluation(const gui::EvaluationDisplay& display);
    void set_reference_height(int height);
    void set_orientation(eng::Color bottom_color);
    [[nodiscard]] const gui::EvaluationDisplay& evaluation() const noexcept { return display_; }

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;

  protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;

  private:
    gui::EvaluationDisplay display_{};
    int reference_height_{0};
    eng::Color bottom_color_{eng::Color::White};
};

#endif // GUI_EVALUATION_BAR_WIDGET_HPP
