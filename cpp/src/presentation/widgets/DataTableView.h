#pragma once
// Table view with frozen leading columns (port of widgets/data_table.py).
//
// M1 placeholder: the table viewer arrives in milestone M3. The class exists now because
// XMLuvation.ui promotes a QTableView to it.

#include <QTableView>

class DataTableView : public QTableView {
    Q_OBJECT
public:
    explicit DataTableView(QWidget *parent = nullptr);
};
