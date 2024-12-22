#include "telegramcommand.h"

#include <QHash>

using namespace Qt::StringLiterals;

namespace {
QString withoutAccents(QString s)
{
    s = s.normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(s.size());
    for (QChar c : std::as_const(s))
        if (c.category() != QChar::Mark_NonSpacing)
            out += c;
    return out;
}
} // namespace

TelegramCommand TelegramCommand::parse(const QString &text, const QString &botUsername)
{
    const QString t = text.trimmed();
    if (!t.startsWith(u'/'))
        return {};
    QStringList parts = t.split(u' ', Qt::SkipEmptyParts);
    QString name = parts.takeFirst().mid(1);

    const qsizetype at = name.indexOf(u'@');
    if (at >= 0) {
        const QString target = name.mid(at + 1);
        if (!botUsername.isEmpty() && target.compare(botUsername, Qt::CaseInsensitive) != 0)
            return {}; // es para otro bot del mismo grupo
        name = name.left(at);
    }
    name = withoutAccents(name.toLower());

    static const QHash<QString, QString> aliases = {
        {u"help"_s, u"ayuda"_s},     {u"cameras"_s, u"camaras"_s},
        {u"photo"_s, u"foto"_s},     {u"snapshot"_s, u"foto"_s},
        {u"captura"_s, u"foto"_s},   {u"record"_s, u"grabar"_s},
        {u"stop"_s, u"parar"_s},     {u"move"_s, u"mover"_s},
        {u"pair"_s, u"vincular"_s},  {u"status"_s, u"camaras"_s},
        {u"estado"_s, u"camaras"_s},
    };
    TelegramCommand cmd;
    cmd.name = aliases.value(name, name);
    cmd.args = parts;
    return cmd;
}
