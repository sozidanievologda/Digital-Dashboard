#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "types.h"

namespace ParticipantSearch {

QString normalizeText(const QString &text);
QStringList words(const QString &text);
QString initials(const QString &name);

struct Fields
{
    QString name;
    QString city;
    QString tags;
    QString contacts;
    QString initials;
    QString haystack;
};

Fields fieldsFor(const UserRow &user, const QVector<UserTag> &tags);
bool matches(const Fields &fields, const QStringList &tokens);
bool containsAll(const QString &haystack, const QStringList &tokens);
int score(const Fields &fields, const QStringList &tokens);

}
