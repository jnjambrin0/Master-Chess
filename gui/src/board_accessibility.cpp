#include "board_accessibility.hpp"

#include "board_widget.hpp"
#include "evaluation_bar_widget.hpp"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QPointer>
#include <QTableView>
#include <QWindow>

#include <array>
#include <memory>
#include <vector>

namespace {

constexpr int kBoardDimension = 8;
constexpr int kBoardCells = kBoardDimension * kBoardDimension;
constexpr double kEvaluationPercent = 100.0;

class AccessibleEvaluation final : public QAccessibleWidget, public QAccessibleValueInterface {
  public:
    explicit AccessibleEvaluation(EvaluationBarWidget* bar)
        : QAccessibleWidget(bar, QAccessible::Indicator) {}
    [[nodiscard]] void* interface_cast(QAccessible::InterfaceType type) override {
        return type == QAccessible::ValueInterface ? static_cast<QAccessibleValueInterface*>(this)
                                                   : QAccessibleWidget::interface_cast(type);
    }
    [[nodiscard]] QVariant currentValue() const override {
        const auto& evaluation = static_cast<EvaluationBarWidget*>(widget())->evaluation();
        if (!evaluation.has_value) {
            return {};
        }
        return evaluation.white_fraction * kEvaluationPercent;
    }
    void setCurrentValue(const QVariant& /*value*/) override {}
    [[nodiscard]] QVariant maximumValue() const override { return kEvaluationPercent; }
    [[nodiscard]] QVariant minimumValue() const override { return 0.0; }
    [[nodiscard]] QVariant minimumStepSize() const override { return 1.0; }
    [[nodiscard]] QAccessible::State state() const override {
        auto result = QAccessibleWidget::state();
        result.readOnly = true;
        return result;
    }
};

class AccessibleBoardCell final : public QAccessibleInterface,
                                  public QAccessibleActionInterface,
                                  public QAccessibleTableCellInterface {
  public:
    AccessibleBoardCell(BoardWidget* board, int index) : board_{board}, index_{index} {}

    [[nodiscard]] bool isValid() const override { return board_ != nullptr; }
    [[nodiscard]] QObject* object() const override { return nullptr; }
    [[nodiscard]] QAccessibleInterface* childAt(int /*screen_x*/, int /*screen_y*/) const override {
        return nullptr;
    }
    [[nodiscard]] QAccessibleInterface* parent() const override {
        return board_ == nullptr ? nullptr : QAccessible::queryAccessibleInterface(board_);
    }
    [[nodiscard]] QAccessibleInterface* child(int /*index*/) const override { return nullptr; }
    [[nodiscard]] int childCount() const override { return 0; }
    [[nodiscard]] int indexOfChild(const QAccessibleInterface* /*child*/) const override {
        return -1;
    }
    [[nodiscard]] QString text(QAccessible::Text text_type) const override {
        if (board_ == nullptr) {
            return {};
        }
        if (text_type == QAccessible::Name) {
            return board_->accessible_square_name(index_);
        }
        if (text_type == QAccessible::Description) {
            return BoardWidget::tr("Chess board square");
        }
        return {};
    }
    void setText(QAccessible::Text /*type*/, const QString& /*text*/) override {}
    [[nodiscard]] QRect rect() const override {
        return board_ == nullptr ? QRect{} : board_->accessible_square_rect(index_);
    }
    [[nodiscard]] QAccessible::Role role() const override { return QAccessible::Cell; }
    [[nodiscard]] QAccessible::State state() const override {
        QAccessible::State result;
        if (board_ == nullptr) {
            result.invalid = true;
            return result;
        }
        result.readOnly = !board_->playable();
        result.selectable = board_->playable();
        result.focusable = true;
        result.focused = board_->accessible_square_focused(index_) && board_->hasFocus();
        result.selected = board_->accessible_square_selected(index_);
        result.disabled = !board_->isEnabled();
        result.invisible = !board_->isVisible();
        return result;
    }
    [[nodiscard]] void* interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::ActionInterface) {
            return static_cast<QAccessibleActionInterface*>(this);
        }
        if (type == QAccessible::TableCellInterface) {
            return static_cast<QAccessibleTableCellInterface*>(this);
        }
        return nullptr;
    }

    [[nodiscard]] QStringList actionNames() const override {
        if (!board_ || !board_->playable()) {
            return {QAccessibleActionInterface::setFocusAction()};
        }
        return {QAccessibleActionInterface::pressAction(),
                QAccessibleActionInterface::setFocusAction()};
    }
    void doAction(const QString& action_name) override {
        if (board_ == nullptr || !board_->isEnabled()) {
            return;
        }
        if (action_name == QAccessibleActionInterface::pressAction()) {
            board_->activate_accessible_square(index_);
        } else if (action_name == QAccessibleActionInterface::setFocusAction()) {
            board_->focus_accessible_square(index_);
        }
    }
    [[nodiscard]] QStringList keyBindingsForAction(const QString& action_name) const override {
        if (action_name == QAccessibleActionInterface::pressAction()) {
            return {QStringLiteral("Space"), QStringLiteral("Return")};
        }
        return {};
    }

    [[nodiscard]] bool isSelected() const override {
        return board_ != nullptr && board_->accessible_square_selected(index_);
    }
    [[nodiscard]] QList<QAccessibleInterface*> columnHeaderCells() const override { return {}; }
    [[nodiscard]] QList<QAccessibleInterface*> rowHeaderCells() const override { return {}; }
    [[nodiscard]] int columnIndex() const override { return index_ % kBoardDimension; }
    [[nodiscard]] int rowIndex() const override { return index_ / kBoardDimension; }
    [[nodiscard]] int columnExtent() const override { return 1; }
    [[nodiscard]] int rowExtent() const override { return 1; }
    [[nodiscard]] QAccessibleInterface* table() const override { return parent(); }

    [[nodiscard]] BoardWidget* board() const noexcept { return board_; }
    [[nodiscard]] int index() const noexcept { return index_; }

  private:
    QPointer<BoardWidget> board_;
    int index_{-1};
};

class AccessibleBoard final : public QAccessibleWidget, public QAccessibleTableInterface {
  public:
    explicit AccessibleBoard(BoardWidget* board)
        : QAccessibleWidget(board, QAccessible::Table, BoardWidget::tr("Chess board")) {}
    AccessibleBoard(const AccessibleBoard&) = delete;
    AccessibleBoard& operator=(const AccessibleBoard&) = delete;
    AccessibleBoard(AccessibleBoard&&) = delete;
    AccessibleBoard& operator=(AccessibleBoard&&) = delete;

    [[nodiscard]] QString text(QAccessible::Text type) const override {
        return type == QAccessible::Name ? BoardWidget::tr("Chess board")
                                         : QAccessibleWidget::text(type);
    }

    ~AccessibleBoard() override {
        for (const auto child_id : child_ids_) {
            if (child_id != 0U && QAccessible::accessibleInterface(child_id) != nullptr) {
                QAccessible::deleteAccessibleInterface(child_id);
            }
        }
    }

    [[nodiscard]] QAccessibleInterface* childAt(int screen_x, int screen_y) const override {
        for (int index = 0; index < childCount(); ++index) {
            if (QAccessibleInterface* candidate = child(index);
                candidate != nullptr && candidate->rect().contains(screen_x, screen_y)) {
#ifdef Q_OS_MACOS
                // Qt 6.10.3 Cocoa must associate the synthetic row placeholder
                // with a cell before a direct hit-test/focus creates its native element.
                // Otherwise replacing that placeholder deletes the table interface.
                if (!cells_traversed_[static_cast<std::size_t>(index)]) {
                    return nullptr;
                }
#endif
                return candidate;
            }
        }
        return nullptr;
    }
    // Registered children are owned by Qt's cache and released in the destructor.
    // NOLINTBEGIN(clang-analyzer-cplusplus.NewDeleteLeaks)
    [[nodiscard]] QAccessibleInterface* child(int index) const override {
        if (index < 0 || index >= childCount()) {
            return nullptr;
        }
        if (child_ids_[static_cast<std::size_t>(index)] == 0U) {
            // Ownership passes to Qt's cache, whose deletion is not modelled by Clang.
            auto cell = std::make_unique<AccessibleBoardCell>(board(), index);
            child_ids_[static_cast<std::size_t>(index)] =
                QAccessible::registerAccessibleInterface(cell.get());
            // The Qt accessibility cache owns registered interfaces until deletion above.
            [[maybe_unused]] auto* registered_cell = cell.release();
        }
        return QAccessible::accessibleInterface(child_ids_[static_cast<std::size_t>(index)]);
    }
    // NOLINTEND(clang-analyzer-cplusplus.NewDeleteLeaks)
    [[nodiscard]] int childCount() const override { return kBoardCells; }
    [[nodiscard]] int indexOfChild(const QAccessibleInterface* child_interface) const override {
        const auto* cell = dynamic_cast<const AccessibleBoardCell*>(child_interface);
        return cell != nullptr && cell->board() == board() ? cell->index() : -1;
    }
    [[nodiscard]] QAccessibleInterface* focusChild() const override {
        if (board() == nullptr || !board()->hasFocus()) {
            return nullptr;
        }
        const auto focused = board()->focused_square();
        if (!focused.has_value()) {
            return nullptr;
        }
        const int index = board()->accessible_index_of(*focused);
#ifdef Q_OS_MACOS
        if (index < 0 || !cells_traversed_[static_cast<std::size_t>(index)]) {
            return nullptr;
        }
#endif
        return child(index);
    }
    [[nodiscard]] void* interface_cast(QAccessible::InterfaceType type) override {
        if (type == QAccessible::TableInterface) {
            return static_cast<QAccessibleTableInterface*>(this);
        }
        return QAccessibleWidget::interface_cast(type);
    }

    [[nodiscard]] QAccessibleInterface* caption() const override { return nullptr; }
    [[nodiscard]] QAccessibleInterface* summary() const override { return nullptr; }
    [[nodiscard]] QAccessibleInterface* cellAt(int row, int column) const override {
        if (row < 0 || row >= kBoardDimension || column < 0 || column >= kBoardDimension) {
            return nullptr;
        }
        const int index = (row * kBoardDimension) + column;
        cells_traversed_[static_cast<std::size_t>(index)] = true;
        return child(index);
    }
    [[nodiscard]] int selectedCellCount() const override {
        return static_cast<int>(selectedCells().size());
    }
    [[nodiscard]] QList<QAccessibleInterface*> selectedCells() const override {
        QList<QAccessibleInterface*> result;
        for (int index = 0; index < childCount(); ++index) {
            if (board()->accessible_square_selected(index)) {
                result.push_back(child(index));
            }
        }
        return result;
    }
    [[nodiscard]] QString columnDescription(int column) const override {
        const eng::Square square = board()->accessible_square_at(column);
        return square.is_valid()
                   ? QString{QChar{static_cast<char16_t>('a' + square.file().index())}}
                   : QString{};
    }
    [[nodiscard]] QString rowDescription(int row) const override {
        const eng::Square square = board()->accessible_square_at(row * kBoardDimension);
        return square.is_valid() ? QString::number(square.rank().index() + 1) : QString{};
    }
    [[nodiscard]] int selectedColumnCount() const override { return 0; }
    [[nodiscard]] int selectedRowCount() const override { return 0; }
    [[nodiscard]] int columnCount() const override { return kBoardDimension; }
    [[nodiscard]] int rowCount() const override { return kBoardDimension; }
    [[nodiscard]] QList<int> selectedColumns() const override { return {}; }
    [[nodiscard]] QList<int> selectedRows() const override { return {}; }
    [[nodiscard]] bool isColumnSelected(int /*column*/) const override { return false; }
    [[nodiscard]] bool isRowSelected(int /*row*/) const override { return false; }
    [[nodiscard]] bool selectRow(int /*row*/) override { return false; }
    [[nodiscard]] bool selectColumn(int /*column*/) override { return false; }
    [[nodiscard]] bool unselectRow(int /*row*/) override { return false; }
    [[nodiscard]] bool unselectColumn(int /*column*/) override { return false; }
    void modelChange(QAccessibleTableModelChangeEvent* /*event*/) override {}

  private:
    [[nodiscard]] BoardWidget* board() const {
        return static_cast<BoardWidget*>(QAccessibleWidget::widget());
    }

    mutable std::array<QAccessible::Id, kBoardCells> child_ids_{};
    mutable std::array<bool, kBoardCells> cells_traversed_{};
};

#ifdef Q_OS_MACOS
// Cocoa's synthetic table rows/columns have the same lifetime fault for a QTableView
// model update. Expose SAN as an actionable, chronological list on macOS. The visual
// view and QAbstractTableModel remain native and identical on all platforms.
[[nodiscard]] int san_offset(const QTableView* view) {
    const auto* model = view->model();
    return model != nullptr && model->rowCount() > 0 &&
                   model->index(0, 1).data().toString().isEmpty()
               ? 1
               : 0;
}

[[nodiscard]] QModelIndex san_index(const QTableView* view, int item) {
    const auto* model = view->model();
    if (model == nullptr || item < 0) {
        return {};
    }
    const int slot = item + san_offset(view);
    const auto index = model->index(slot / 2, 1 + (slot % 2));
    return index.data().toString().isEmpty() ? QModelIndex{} : index;
}

class AccessibleSanItem final : public QAccessibleInterface, public QAccessibleActionInterface {
  public:
    AccessibleSanItem(QTableView* view, int item) : view_{view}, item_{item} {}
    [[nodiscard]] bool isValid() const override {
        return view_ != nullptr && san_index(view_, item_).isValid();
    }
    [[nodiscard]] QObject* object() const override { return nullptr; }
    [[nodiscard]] QAccessibleInterface* parent() const override {
        return view_ == nullptr ? nullptr : QAccessible::queryAccessibleInterface(view_);
    }
    [[nodiscard]] QAccessibleInterface* childAt(int /*screen_x*/, int /*screen_y*/) const override {
        return nullptr;
    }
    [[nodiscard]] QAccessibleInterface* child(int /*index*/) const override { return nullptr; }
    [[nodiscard]] int childCount() const override { return 0; }
    [[nodiscard]] int indexOfChild(const QAccessibleInterface* /*child*/) const override {
        return -1;
    }
    [[nodiscard]] QString text(QAccessible::Text type) const override {
        if (!isValid() || type != QAccessible::Name) {
            return {};
        }
        const auto index = san_index(view_, item_);
        return QStringLiteral("%1 %2: %3")
            .arg(index.siblingAtColumn(0).data().toString(),
                 view_->model()->headerData(index.column(), Qt::Horizontal).toString(),
                 index.data().toString());
    }
    void setText(QAccessible::Text /*type*/, const QString& /*text*/) override {}
    [[nodiscard]] QRect rect() const override {
        if (!isValid()) {
            return {};
        }
        auto result = view_->visualRect(san_index(view_, item_));
        result.moveTopLeft(view_->viewport()->mapToGlobal(result.topLeft()));
        return result;
    }
    [[nodiscard]] QAccessible::Role role() const override { return QAccessible::ListItem; }
    [[nodiscard]] QAccessible::State state() const override {
        QAccessible::State result;
        result.invalid = !isValid();
        result.selectable = true;
        result.focusable = true;
        result.invisible = view_ == nullptr || !view_->isVisible();
        result.disabled = view_ == nullptr || !view_->isEnabled();
        result.selected = isValid() && view_->currentIndex() == san_index(view_, item_);
        result.focused = result.selected && view_->hasFocus();
        return result;
    }
    [[nodiscard]] void* interface_cast(QAccessible::InterfaceType type) override {
        return type == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface*>(this)
                                                    : nullptr;
    }
    [[nodiscard]] QStringList actionNames() const override {
        return {QAccessibleActionInterface::pressAction(),
                QAccessibleActionInterface::setFocusAction()};
    }
    void doAction(const QString& action) override {
        if (!isValid() || !view_->isEnabled()) {
            return;
        }
        const auto index = san_index(view_, item_);
        view_->setFocus(Qt::OtherFocusReason);
        view_->setCurrentIndex(index);
        view_->scrollTo(index);
        if (action == QAccessibleActionInterface::pressAction()) {
            emit view_->clicked(index);
        }
    }
    [[nodiscard]] QStringList keyBindingsForAction(const QString& /*action*/) const override {
        return {};
    }
    [[nodiscard]] QTableView* view() const noexcept { return view_; }
    [[nodiscard]] int item() const noexcept { return item_; }

  private:
    QPointer<QTableView> view_;
    int item_;
};

class AccessibleSanList final : public QAccessibleWidget {
  public:
    explicit AccessibleSanList(QTableView* view) : QAccessibleWidget(view, QAccessible::List) {}
    AccessibleSanList(const AccessibleSanList&) = delete;
    AccessibleSanList& operator=(const AccessibleSanList&) = delete;
    AccessibleSanList(AccessibleSanList&&) = delete;
    AccessibleSanList& operator=(AccessibleSanList&&) = delete;
    ~AccessibleSanList() override {
        for (const auto child_id : child_ids_) {
            QAccessible::deleteAccessibleInterface(child_id);
        }
    }
    [[nodiscard]] int childCount() const override {
        const auto* model = view()->model();
        if (model == nullptr || model->rowCount() == 0) {
            return 0;
        }
        const auto rows = model->rowCount();
        const int tail = model->index(rows - 1, 2).data().toString().isEmpty() ? 1 : 0;
        return (rows * 2) - san_offset(view()) - tail;
    }
    // Registered interfaces are owned by Qt's cache and deleted by this list's destructor.
    // NOLINTBEGIN(clang-analyzer-cplusplus.NewDeleteLeaks)
    [[nodiscard]] QAccessibleInterface* child(int index) const override {
        if (index < 0 || index >= childCount()) {
            return nullptr;
        }
        while (std::cmp_less_equal(child_ids_.size(), index)) {
            auto item =
                std::make_unique<AccessibleSanItem>(view(), static_cast<int>(child_ids_.size()));
            child_ids_.push_back(QAccessible::registerAccessibleInterface(item.get()));
            [[maybe_unused]] auto* registered_item = item.release();
        }
        return QAccessible::accessibleInterface(child_ids_[static_cast<std::size_t>(index)]);
    }
    // NOLINTEND(clang-analyzer-cplusplus.NewDeleteLeaks)
    [[nodiscard]] int indexOfChild(const QAccessibleInterface* candidate) const override {
        const auto* item = dynamic_cast<const AccessibleSanItem*>(candidate);
        return item != nullptr && item->view() == view() ? item->item() : -1;
    }
    [[nodiscard]] QAccessibleInterface* childAt(int screen_x, int screen_y) const override {
        return child(index_for_model(
            view()->indexAt(view()->viewport()->mapFromGlobal(QPoint{screen_x, screen_y}))));
    }
    [[nodiscard]] QAccessibleInterface* focusChild() const override {
        return view()->hasFocus() ? child(index_for_model(view()->currentIndex())) : nullptr;
    }

  private:
    [[nodiscard]] QTableView* view() const { return static_cast<QTableView*>(widget()); }
    [[nodiscard]] int index_for_model(const QModelIndex& index) const {
        return !index.isValid() || index.column() == 0 || index.data().toString().isEmpty()
                   ? -1
                   : (index.row() * 2) + index.column() - 1 - san_offset(view());
    }
    mutable std::vector<QAccessible::Id> child_ids_;
};
#endif

[[nodiscard]] QAccessibleInterface* board_accessibility_factory(const QString& class_name,
                                                                QObject* object) {
    // Qt takes ownership of every interface returned by an accessibility factory.
    // NOLINTBEGIN(cppcoreguidelines-owning-memory)
    if (class_name == QStringLiteral("BoardWidget")) {
        return new AccessibleBoard{qobject_cast<BoardWidget*>(object)};
    }
    if (class_name == QStringLiteral("EvaluationBarWidget")) {
        return new AccessibleEvaluation{qobject_cast<EvaluationBarWidget*>(object)};
    }
#ifdef Q_OS_MACOS
    if (class_name == QStringLiteral("QTableView") &&
        object->objectName() == QStringLiteral("moveTable")) {
        return new AccessibleSanList{qobject_cast<QTableView*>(object)};
    }
#endif
    if (class_name == QStringLiteral("QWidget") &&
        object->objectName() == QStringLiteral("evaluationGraph")) {
        return new QAccessibleWidget{qobject_cast<QWidget*>(object), QAccessible::Chart};
    }
    return nullptr;
    // NOLINTEND(cppcoreguidelines-owning-memory)
}

} // namespace

void install_board_accessibility() {
    static const bool installed = []() {
        QAccessible::installFactory(board_accessibility_factory);
        return true;
    }();
    (void)installed;
}
