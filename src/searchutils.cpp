#include "searchutils.h"

namespace ParticipantSearch {

QString normalizeText(const QString &text)
{
    const QString folded = text.toCaseFolded();
    QString normalized;
    normalized.reserve(folded.size());
    bool pendingSpace = false;

    for (QChar character : folded) {
        if (character == QChar(0x0451))
            character = QChar(0x0435);

        if (character.isLetterOrNumber()) {
            if (pendingSpace && !normalized.isEmpty())
                normalized.append(QLatin1Char(' '));
            pendingSpace = false;
            normalized.append(character);
        } else {
            pendingSpace = true;
        }
    }
    return normalized;
}

QStringList words(const QString &text)
{
    return normalizeText(text).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

QString initials(const QString &name)
{
    QString result;
    const QStringList parts = normalizeText(name).split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &part : parts) {
        if (!part.isEmpty())
            result.append(part.front());
    }
    return result;
}

Fields fieldsFor(const UserRow &user, const QVector<UserTag> &tags)
{
    Fields fields;
    fields.name = normalizeText(user.name);
    fields.city = normalizeText(user.city);

    QStringList tagNames;
    tagNames.reserve(tags.size());
    for (const UserTag &tag : tags)
        tagNames.append(tag.name);

    fields.tags = normalizeText(tagNames.join(QLatin1Char(' ')));
    fields.contacts = normalizeText(user.phone + QLatin1Char(' ') + user.email);
    fields.initials = initials(user.name);
    fields.haystack = fields.name + QLatin1Char(' ') + fields.city + QLatin1Char(' ')
        + fields.tags + QLatin1Char(' ') + fields.contacts + QLatin1Char(' ') + fields.initials;
    return fields;
}

bool matches(const Fields &fields, const QStringList &tokens)
{
    for (const QString &token : tokens) {
        if (!token.isEmpty() && !fields.haystack.contains(token))
            return false;
    }
    return true;
}

bool containsAll(const QString &haystack, const QStringList &tokens)
{
    if (haystack.isEmpty())
        return false;
    for (const QString &token : tokens) {
        if (!token.isEmpty() && !haystack.contains(token))
            return false;
    }
    return true;
}

int score(const Fields &fields, const QStringList &tokens)
{
    if (tokens.isEmpty())
        return 0;

    const QString phrase = tokens.join(QLatin1Char(' '));
    const QString compact = tokens.join(QString());
    int result = 0;

    if (fields.name == phrase)
        result += 1000;
    else if (!phrase.isEmpty() && fields.name.startsWith(phrase))
        result += 800;

    const QStringList nameParts = fields.name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (!nameParts.isEmpty() && !tokens.isEmpty() && nameParts.first().startsWith(tokens.first()))
        result += 500;

    if (!phrase.isEmpty() && fields.name.contains(phrase))
        result += 200;

    for (const QString &token : tokens) {
        if (!token.isEmpty() && fields.name.contains(token))
            result += 20;
    }

    if (!fields.initials.isEmpty() && !compact.isEmpty()) {
        if (fields.initials == compact)
            result += 400;
        else if (fields.initials.startsWith(compact))
            result += 250;
        else if (fields.initials.contains(compact))
            result += 150;
    }

    if (containsAll(fields.city, tokens))
        result += 80;
    if (containsAll(fields.tags, tokens))
        result += 60;
    if (containsAll(fields.contacts, tokens))
        result += 40;

    return result;
}

}
