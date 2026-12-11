#ifndef GUI_MOVE_LIST_MODEL_HPP
#define GUI_MOVE_LIST_MODEL_HPP

#include <QAbstractTableModel>

#include <cstddef>
#include <optional>
#include <vector>

class GuiGameState;

class MoveListModel final : public QAbstractTableModel {
    Q_OBJECT

  public:
    static constexpr int CurrentPlyRole = Qt::UserRole + 1;

    explicit MoveListModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] int columnCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index,
                                int role = Qt::DisplayRole) const override;
    [[nodiscard]] QVariant headerData(int section, Qt::Orientation orientation,
                                      int role = Qt::DisplayRole) const override;

    [[nodiscard]] QModelIndex index_for_ply(std::size_t ply) const;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    void set_game(const GuiGameState& game);
    void set_current_ply(std::size_t ply);
    void retranslate_headers();
    [[nodiscard]] std::optional<std::size_t> ply_for_index(const QModelIndex& index) const;

  private:
    std::vector<QString> notation_;
    int first_number_{1};
    int offset_{0};
    std::size_t current_ply_{0};
};

#endif // GUI_MOVE_LIST_MODEL_HPP
