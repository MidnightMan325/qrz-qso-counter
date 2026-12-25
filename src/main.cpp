// QRZ QSO Counter - shows the Book Totals from a QRZ logbook stats page,
// refreshes once a minute, rolls the digits when the count changes and
// plays a chosen sound when it goes up.
//
// Usage: qrz-qso-counter [CALLSIGN]
//   With no callsign, uses the last one chosen (asks on the first run).
// Right-click the window for: Refresh now, Change callsign, Sound on new QSO,
// a test, and Quit.

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QEasingCurve>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWidget>
#include <cmath>

static const int kRefreshMs = 60 * 1000;   // once a minute
static const int kRollMs = 1200;           // length of the digit roll

// ---------------------------------------------------------------------------
// A number display whose changed digits roll vertically, odometer style.
// Going up, digits scroll upward through each value in between.
class RollingNumber : public QWidget
{
public:
    explicit RollingNumber(QWidget *parent = nullptr) : QWidget(parent)
    {
        QFont f(QStringLiteral("DejaVu Sans"));
        f.setPixelSize(52);
        f.setBold(true);
        setFont(f);
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
        setFixedHeight(QFontMetrics(f).height() + 4);

        m_anim.setStartValue(0.0);
        m_anim.setEndValue(1.0);
        m_anim.setDuration(kRollMs);
        m_anim.setEasingCurve(QEasingCurve::OutCubic);
        connect(&m_anim, &QVariantAnimation::valueChanged, this,
                [this](const QVariant &v) { m_progress = v.toDouble(); update(); });
    }

    void setValue(qint64 value, bool animate)
    {
        if (m_hasValue && value == m_to)
            return;
        m_anim.stop();
        m_from = m_hasValue ? m_to : value;
        m_to = value;
        m_hasValue = true;
        m_progress = 1.0;
        if (animate && m_from != m_to) {
            m_progress = 0.0;
            m_anim.start();
        }
        updateGeometry();
        update();
    }

    QSize sizeHint() const override
    {
        const int digits = m_hasValue ? QString::number(m_to).size() : 4;
        return QSize(digitWidth() * qMax(digits, 4) + 16, height());
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::TextAntialiasing);
        p.setFont(font());
        p.setPen(QColor(255, 255, 255));
        p.setClipRect(rect());

        QString a = m_hasValue ? QString::number(m_from) : QStringLiteral("-");
        QString b = m_hasValue ? QString::number(m_to) : QStringLiteral("-");
        const int n = qMax(a.size(), b.size());
        a = a.rightJustified(n, ' ');
        b = b.rightJustified(n, ' ');

        const int cw = digitWidth();
        const int h = height();
        const int x0 = (width() - n * cw) / 2;
        const bool up = m_to >= m_from;

        auto drawAt = [&](QChar c, int x, double dy) {
            p.drawText(QRectF(x, dy, cw, h), Qt::AlignCenter, QString(c));
        };

        for (int i = 0; i < n; ++i) {
            const int x = x0 + i * cw;
            const QChar ca = a.at(i), cb = b.at(i);

            if (ca == cb || m_progress >= 1.0) {
                drawAt(cb, x, 0);
            } else if (ca.isDigit() && cb.isDigit()) {
                // Roll through each digit between old and new.
                const int da = ca.digitValue(), db = cb.digitValue();
                const int steps = up ? (db - da + 10) % 10 : (da - db + 10) % 10;
                const double off = m_progress * steps;
                const int k = int(std::floor(off));
                const double shift = (off - k) * h;
                const int cur = up ? (da + k) % 10 : (da - k + 100) % 10;
                const int next = up ? (cur + 1) % 10 : (cur + 9) % 10;
                if (up) {
                    drawAt(QChar('0' + cur), x, -shift);
                    drawAt(QChar('0' + next), x, h - shift);
                } else {
                    drawAt(QChar('0' + cur), x, shift);
                    drawAt(QChar('0' + next), x, -h + shift);
                }
            } else {
                // A digit appearing or disappearing (e.g. 999 -> 1000): slide it.
                const double shift = m_progress * h;
                if (up) {
                    drawAt(ca, x, -shift);
                    drawAt(cb, x, h - shift);
                } else {
                    drawAt(ca, x, shift);
                    drawAt(cb, x, -h + shift);
                }
            }
        }
    }

private:
    int digitWidth() const
    {
        const QFontMetrics fm(font());
        int w = 0;
        for (char c = '0'; c <= '9'; ++c)
            w = qMax(w, fm.horizontalAdvance(QLatin1Char(c)));
        return w;
    }

    qint64 m_from = 0, m_to = 0;
    bool m_hasValue = false;
    double m_progress = 1.0;
    QVariantAnimation m_anim;
};

// ---------------------------------------------------------------------------
class QsoWindow : public QWidget
{
public:
    explicit QsoWindow(const QString &call, QWidget *parent = nullptr)
        : QWidget(parent), m_call(call.trimmed().toUpper())
    {
        auto *title = m_title = new QLabel;
        title->setObjectName("title");
        applyCallsignText();
        m_number = new RollingNumber;
        auto *caption = new QLabel(QStringLiteral("total QSOs"));
        caption->setObjectName("caption");
        m_confirmed = new QLabel;
        m_confirmed->setObjectName("confirmed");
        m_status = new QLabel(QStringLiteral("Loading..."));
        m_status->setObjectName("status");

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(24, 16, 24, 12);
        layout->setSpacing(2);
        title->setAlignment(Qt::AlignCenter);
        layout->addWidget(title);
        layout->addSpacing(6);
        layout->addWidget(m_number);
        for (QLabel *l : {caption, m_confirmed}) {
            l->setAlignment(Qt::AlignCenter);
            layout->addWidget(l);
        }
        layout->addSpacing(8);
        m_status->setAlignment(Qt::AlignCenter);
        layout->addWidget(m_status);

        // Styles are scoped by object name so the right-click menu and the
        // file chooser keep the normal desktop look.
        setObjectName("main");
        setAttribute(Qt::WA_StyledBackground, true);
        setStyleSheet(
            "#main { background: #0f2547; }"
            "#title, #caption, #confirmed, #status { font-family: 'DejaVu Sans', Arial, sans-serif; }"
            "#title { color: #f2b632; font-size: 16px; font-weight: bold; letter-spacing: 2px; }"
            "#caption { color: #9fb6d9; font-size: 12px; }"
            "#confirmed { color: #f2b632; font-size: 15px; }"
            "#status { color: #6f86a8; font-size: 10px; }");
        setMinimumWidth(280);

        m_soundPath = QSettings().value(QStringLiteral("soundPath"), defaultSound()).toString();
        buildMenu();

        m_net.setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
        connect(&m_net, &QNetworkAccessManager::finished, this,
                [this](QNetworkReply *reply) { handleReply(reply); });

        connect(&m_timer, &QTimer::timeout, this, [this] { refresh(); });
        m_timer.start(kRefreshMs);
        refresh();
    }

private:
    // ---- sounds -----------------------------------------------------------
    struct BuiltIn { const char *name; const char *path; };
    static QList<BuiltIn> builtIns()
    {
        static const QList<BuiltIn> all = {
            {"Complete (chime)", "/usr/share/sounds/freedesktop/stereo/complete.oga"},
            {"Bell", "/usr/share/sounds/freedesktop/stereo/bell.oga"},
            {"Message", "/usr/share/sounds/freedesktop/stereo/message.oga"},
            {"New message", "/usr/share/sounds/freedesktop/stereo/message-new-instant.oga"},
            {"Information", "/usr/share/sounds/freedesktop/stereo/dialog-information.oga"},
            {"Login", "/usr/share/sounds/freedesktop/stereo/service-login.oga"},
            {"Camera shutter", "/usr/share/sounds/freedesktop/stereo/camera-shutter.oga"},
            {"Yaru complete", "/usr/share/sounds/Yaru/stereo/complete.oga"},
            {"Yaru bell", "/usr/share/sounds/Yaru/stereo/bell.oga"},
        };
        QList<BuiltIn> present;
        for (const BuiltIn &b : all)
            if (QFileInfo::exists(QString::fromUtf8(b.path)))
                present << b;
        return present;
    }

    static QString defaultSound()
    {
        const QList<BuiltIn> b = builtIns();
        return b.isEmpty() ? QString() : QString::fromUtf8(b.first().path);
    }

    void playSound()
    {
        if (m_soundPath.isEmpty())
            return;
        for (const char *prog : {"paplay", "pw-play", "aplay"}) {
            const QString exe = QStandardPaths::findExecutable(QString::fromUtf8(prog));
            if (!exe.isEmpty()) {
                QProcess::startDetached(exe, {m_soundPath});
                return;
            }
        }
        m_status->setText(QStringLiteral("No audio player found (paplay / pw-play / aplay)"));
    }

    void setSound(const QString &path)
    {
        m_soundPath = path;
        QSettings().setValue(QStringLiteral("soundPath"), path);
        updateSoundChecks();
        playSound();   // preview
    }

    void updateSoundChecks()
    {
        bool matched = false;
        for (QAction *a : m_soundGroup->actions()) {
            if (a == m_customAct)
                continue;
            const bool on = a->data().toString() == m_soundPath;
            a->setChecked(on);
            matched |= on;
        }
        const bool custom = !matched && !m_soundPath.isEmpty();
        m_customAct->setVisible(custom);
        m_customAct->setText(QStringLiteral("Custom: ") + QFileInfo(m_soundPath).fileName());
        m_customAct->setChecked(custom);
    }

    // ---- right-click menu -------------------------------------------------
    void buildMenu()
    {
        setContextMenuPolicy(Qt::ActionsContextMenu);

        auto *refreshAct = new QAction(QStringLiteral("Refresh now"), this);
        connect(refreshAct, &QAction::triggered, this, [this] { refresh(); });
        addAction(refreshAct);

        auto *callAct = new QAction(QStringLiteral("Change callsign..."), this);
        connect(callAct, &QAction::triggered, this, [this] { askForCallsign(); });
        addAction(callAct);

        auto *soundMenu = new QMenu(QStringLiteral("Sound on new QSO"), this);
        m_soundGroup = new QActionGroup(soundMenu);
        m_soundGroup->setExclusive(true);

        auto addChoice = [&](const QString &label, const QString &path) {
            QAction *a = soundMenu->addAction(label);
            a->setCheckable(true);
            a->setData(path);
            m_soundGroup->addAction(a);
            connect(a, &QAction::triggered, this, [this, path] { setSound(path); });
            return a;
        };
        addChoice(QStringLiteral("None (silent)"), QString());
        for (const BuiltIn &b : builtIns())
            addChoice(QString::fromUtf8(b.name), QString::fromUtf8(b.path));

        m_customAct = soundMenu->addAction(QString());
        m_customAct->setCheckable(true);
        m_soundGroup->addAction(m_customAct);
        connect(m_customAct, &QAction::triggered, this, [this] { playSound(); });

        soundMenu->addSeparator();
        QAction *chooseAct = soundMenu->addAction(QStringLiteral("Choose sound file..."));
        connect(chooseAct, &QAction::triggered, this, [this] {
            const QString f = QFileDialog::getOpenFileName(
                this, QStringLiteral("Choose a sound"), QDir::homePath(),
                QStringLiteral("Sounds (*.wav *.oga *.ogg *.flac *.mp3);;All files (*)"));
            if (!f.isEmpty())
                setSound(f);
            else
                updateSoundChecks();
        });
        QAction *playAct = soundMenu->addAction(QStringLiteral("Play current sound"));
        connect(playAct, &QAction::triggered, this, [this] { playSound(); });

        QAction *soundMenuAct = new QAction(QStringLiteral("Sound on new QSO"), this);
        soundMenuAct->setMenu(soundMenu);
        addAction(soundMenuAct);
        updateSoundChecks();

        auto *testAct = new QAction(QStringLiteral("Test: simulate a new QSO"), this);
        connect(testAct, &QAction::triggered, this, [this] {
            if (!m_hasData)
                return;
            // Display only; the next refresh puts the real total back.
            m_number->setValue(m_lastTotal + 1, true);
            playSound();
        });
        addAction(testAct);

        auto *sep = new QAction(this);
        sep->setSeparator(true);
        addAction(sep);

        auto *quitAct = new QAction(QStringLiteral("Quit"), this);
        connect(quitAct, &QAction::triggered, qApp, &QApplication::quit);
        addAction(quitAct);
    }

    // ---- callsign ---------------------------------------------------------
    void applyCallsignText()
    {
        setWindowTitle(m_call + " - QRZ Logbook");
        m_title->setText(m_call + " LOGBOOK");
    }

    void askForCallsign()
    {
        bool ok = false;
        const QString entered = QInputDialog::getText(
            this, QStringLiteral("Change callsign"),
            QStringLiteral("Callsign to show:"), QLineEdit::Normal, m_call, &ok);
        if (!ok)
            return;
        const QString call = entered.trimmed().toUpper();
        static const QRegularExpression valid(QStringLiteral("^[A-Z0-9/]{3,15}$"));
        if (!valid.match(call).hasMatch()) {
            QMessageBox::warning(this, QStringLiteral("Change callsign"),
                                 QStringLiteral("\"%1\" doesn't look like a callsign.\n"
                                                "Use letters, digits and / only.").arg(entered));
            return;
        }
        if (call == m_call)
            return;

        m_call = call;
        QSettings().setValue(QStringLiteral("callsign"), m_call);
        applyCallsignText();

        // Start fresh: the first total for the new call shows without a roll or sound.
        m_hasData = false;
        m_lastTotal = 0;
        m_lastGain.clear();
        m_confirmed->clear();
        m_status->setText(QStringLiteral("Loading %1...").arg(m_call));
        m_timer.start(kRefreshMs);   // restart the one-minute countdown
        refresh();
    }

    // ---- network ----------------------------------------------------------
    void refresh()
    {
        const QUrl url(QStringLiteral("https://logbook.qrz.com/lbstat/%1/").arg(m_call));
        QNetworkRequest req(url);
        req.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("QRZ-QSO-Counter/1.2 (Qt desktop widget)"));
        req.setAttribute(QNetworkRequest::User, m_call);   // which call this reply is for
        m_net.get(req);
    }

    void handleReply(QNetworkReply *reply)
    {
        reply->deleteLater();
        // Ignore a reply that was still on its way when the callsign changed.
        if (reply->request().attribute(QNetworkRequest::User).toString() != m_call)
            return;
        const QString now = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));

        if (reply->error() != QNetworkReply::NoError) {
            m_status->setText(QStringLiteral("Update failed at %1: %2")
                                  .arg(now, reply->errorString()));
            return;
        }

        // Turn the page into plain text, e.g. "... Book Totals: 1874 QSOs 1251 confirmed ..."
        QString text = QString::fromUtf8(reply->readAll());
        static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
        text.replace(tags, QStringLiteral(" "));
        text.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));

        static const QRegularExpression totalRe(
            QStringLiteral("Book Totals:\\s*([\\d,]+)\\s*QSOs"),
            QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression confRe(
            QStringLiteral("([\\d,]+)\\s*confirmed"),
            QRegularExpression::CaseInsensitiveOption);

        const QRegularExpressionMatch match = totalRe.match(text);
        bool ok = false;
        const qint64 total = match.hasMatch()
            ? match.captured(1).remove(QLatin1Char(',')).toLongLong(&ok) : 0;
        if (!ok) {
            m_status->setText(QStringLiteral("Couldn't find totals on the page (%1)").arg(now));
            return;
        }

        const bool first = !m_hasData;
        const qint64 gained = first ? 0 : total - m_lastTotal;
        m_number->setValue(total, !first);
        if (gained > 0)
            playSound();
        m_lastTotal = total;
        m_hasData = true;

        const QRegularExpressionMatch conf = confRe.match(text, match.capturedEnd());
        m_confirmed->setText(conf.hasMatch() ? conf.captured(1) + QStringLiteral(" confirmed")
                                             : QString());

        if (gained > 0)
            m_lastGain = QStringLiteral("  (+%1 at %2)").arg(gained).arg(now);
        m_status->setText(QStringLiteral("Updated %1").arg(now) + m_lastGain);
    }

    QString m_call;
    QLabel *m_title = nullptr;
    RollingNumber *m_number = nullptr;
    QLabel *m_confirmed = nullptr;
    QLabel *m_status = nullptr;
    QActionGroup *m_soundGroup = nullptr;
    QAction *m_customAct = nullptr;
    QString m_soundPath;
    QString m_lastGain;
    qint64 m_lastTotal = 0;
    bool m_hasData = false;
    QNetworkAccessManager m_net;
    QTimer m_timer;
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("qrz-qso-counter"));
    app.setApplicationName(QStringLiteral("QRZ QSO Counter"));
    app.setDesktopFileName(QStringLiteral("qrz-qso-counter"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("qrz-qso-counter")));

    // A callsign on the command line wins; otherwise the last one chosen from
    // the menu; on the very first run, ask for one.
    const QStringList args = app.arguments();
    QString call;
    if (args.size() > 1) {
        call = args.at(1);
    } else {
        QSettings settings;
        if (!settings.contains(QStringLiteral("callsign"))) {
            bool ok = false;
            const QString entered = QInputDialog::getText(
                nullptr, QStringLiteral("QRZ QSO Counter"),
                QStringLiteral("Which callsign's QRZ logbook should I show?"),
                QLineEdit::Normal, QString(), &ok).trimmed().toUpper();
            static const QRegularExpression valid(QStringLiteral("^[A-Z0-9/]{3,15}$"));
            if (!ok || !valid.match(entered).hasMatch())
                return 0;
            settings.setValue(QStringLiteral("callsign"), entered);
        }
        call = settings.value(QStringLiteral("callsign")).toString();
    }

    QsoWindow w(call);
    w.show();
    return app.exec();
}
