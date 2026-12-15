#pragma once

#include <QList>
#include <QListView>
#include <QPair>
#include <QString>

class QStandardItemModel;

// Beside the Countries page's list while the page is wide: the listed
// countries, in the list's order, to jump to. The country the list is
// showing is the current one.
class CountryIndex : public QListView
{
    Q_OBJECT

public:
    // A country's code and name.
    using Country = QPair<QString, QString>;

    explicit CountryIndex(QWidget* parent = nullptr);

    void setCountries(const QList<Country>& countries);
    // How wide the index must be to show all these names whole.
    [[nodiscard]] int fittingWidth(const QStringList& names) const;
    // Marks the country the list is showing, without jumping to it.
    void follow(const QString& countryCode);

signals:
    // Clicked, or reached with the keyboard.
    void countryPicked(const QString& countryCode);

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    QStandardItemModel* m_model;
    QList<Country> m_countries;
    // Only a change the keyboard makes jumps; a click jumps through clicked().
    bool m_byKeyboard = false;
};
