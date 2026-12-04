#include "ImportSheet.h"

ImportSheet::ImportSheet(QWidget *parent) : QWidget(parent) {}

void ImportSheet::showPreview(const ImportPreview &) {}

ImportPreview ImportSheet::editedPreview() const { return {}; }

CsvColumns ImportSheet::chosenColumns() const { return {}; }

void ImportSheet::chooseCategory(int, const QString &) {}

void ImportSheet::setDark(bool) {}
