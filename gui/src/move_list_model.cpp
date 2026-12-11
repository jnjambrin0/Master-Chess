#include "move_list_model.hpp"

#include "game_state.hpp"

#include <QFont>

#include <algorithm>

MoveListModel::MoveListModel(QObject* parent) : QAbstractTableModel(parent) {}

void MoveListModel::retranslate_headers() { emit headerDataChanged(Qt::Horizontal, 0, 2); }

int MoveListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid()
               ? 0
               : (notation_.empty() ? 0 : (static_cast<int>(notation_.size()) + offset_ + 1) / 2);
}

int MoveListModel::columnCount(const QModelIndex& parent) const { return parent.isValid() ? 0 : 3; }

QVariant MoveListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= rowCount() || index.column() < 0 ||
        index.column() >= columnCount()) {
        return {};
    }

    const auto ply = ply_for_index(index);

    if (role == CurrentPlyRole) {
        return ply.has_value() && *ply == current_ply_;
    }
    if (role == Qt::FontRole && ply.has_value() && *ply == current_ply_) {
        QFont font;
        font.setBold(true);
        return font;
    }
    if (role == Qt::TextAlignmentRole) {
        return index.column() == 0 ? QVariant{Qt::AlignRight | Qt::AlignVCenter}
                                   : QVariant{Qt::AlignLeft | Qt::AlignVCenter};
    }
    if (role != Qt::DisplayRole) {
        return {};
    }
    if (index.column() == 0) {
        return QStringLiteral("%1.").arg(first_number_ + index.row());
    }
    return ply ? QVariant{notation_[*ply - 1]} : QVariant{};
}

QVariant MoveListModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
        return {};
    }
    switch (section) {
    case 0:
        return tr("Move");
    case 1:
        return tr("White");
    case 2:
        return tr("Black");
    default:
        return {};
    }
}

void MoveListModel::set_game(const GuiGameState& game) {
    const auto& start = game.initial_position();
    const int offset = start.side_to_move() == eng::Color::Black ? 1 : 0;
    const int number = start.fullmove_number();
    const bool append =
        offset_ == offset && first_number_ == number &&
        game.notation().size() >= notation_.size() &&
        std::equal(notation_.begin(), notation_.end(), game.notation().begin(),
                   [](const QString& stored, const std::string& san) {
                       return stored ==
                              QLatin1StringView(san.data(), static_cast<qsizetype>(san.size()));
                   });
    if (append && notation_.size() == game.notation().size()) {
        set_current_ply(game.current_ply());
        return;
    }
    const int old_rows = rowCount();
    const int count =
        game.notation().empty() ? 0 : (static_cast<int>(game.notation().size()) + offset + 1) / 2;
    if (!append) {
        beginResetModel();
        offset_ = offset;
        first_number_ = number;
        notation_.clear();
    } else if (count > old_rows) {
        beginInsertRows({}, old_rows, count - 1);
    }
    for (auto i = notation_.size(); i < game.notation().size(); ++i) {
        notation_.push_back(QString::fromStdString(game.notation()[i]));
    }
    if (!append) {
        endResetModel();
    } else {
        if (count > old_rows) {
            endInsertRows();
        }
        if (old_rows > 0) {
            emit dataChanged(index(old_rows - 1, 2), index(old_rows - 1, 2));
        }
    }
    set_current_ply(game.current_ply());
}

void MoveListModel::set_current_ply(std::size_t ply) {
    if (current_ply_ == ply) {
        return;
    }
    const auto old = index_for_ply(current_ply_);
    current_ply_ = ply;
    for (const auto& cell : {old, index_for_ply(ply)}) {
        if (cell.isValid()) {
            emit dataChanged(cell, cell, {Qt::FontRole, CurrentPlyRole});
        }
    }
}

QModelIndex MoveListModel::index_for_ply(std::size_t ply) const {
    if (!ply || ply > notation_.size()) {
        return {};
    }
    const int slot = static_cast<int>(ply) - 1 + offset_;
    return index(slot / 2, 1 + slot % 2);
}

Qt::ItemFlags MoveListModel::flags(const QModelIndex& cell) const {
    if (cell.isValid() && cell.column() == 0) {
        return Qt::ItemIsEnabled;
    }
    return ply_for_index(cell) ? QAbstractTableModel::flags(cell) : Qt::NoItemFlags;
}

std::optional<std::size_t> MoveListModel::ply_for_index(const QModelIndex& cell) const {
    if (!cell.isValid() || cell.model() != this || cell.column() < 1 || cell.column() > 2) {
        return {};
    }
    const int ply = cell.row() * 2 + cell.column() - offset_;
    if (ply < 1 || std::cmp_greater(ply, notation_.size())) {
        return {};
    }
    return static_cast<std::size_t>(ply);
}
