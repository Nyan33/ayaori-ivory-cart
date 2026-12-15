// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <QAbstractListModel>
#include <QListView>
#include <functional>
#include <vector>

namespace ivory::ui {
struct Program {
    QString label, number;
    int id{};
};
class Bank final : public QAbstractListModel {
  public:
    explicit Bank(QObject* parent);
    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& item, int role) const override;
    void replace(std::vector<Program>);
    void filter(const QString&);
    const Program* find(int number) const;
    int row(int number) const;

  private:
    std::vector<Program> programs;
    std::vector<int> view;
    QString needle;
};
class ChoiceList final : public QListView {
  public:
    explicit ChoiceList(QWidget*);
    std::function<void(int)> selectProgram, previewProgram;
    Bank* bank;
    void position(int id);

  protected:
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void paintEvent(QPaintEvent*) override;

  private:
    QPersistentModelIndex press;
    QPoint start;
};
} // namespace ivory::ui
