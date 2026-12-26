// HippoGram: own game in the bio and friends' games from Steam.
#include "window/hippo_games.h"

#include "apiwrap.h"
#include "base/timer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "lang/lang_keys.h"
#include "main/main_session.h"
#include "settings.h" // cWorkingDir
#include "ui/layers/generic_box.h"
#include "ui/widgets/checkbox.h"
#include "ui/widgets/fields/input_field.h"
#include "window/window_session_controller.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"

#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>
#include <QtCore/QUrlQuery>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif // Q_OS_WIN

namespace HippoGames {
namespace {

[[nodiscard]] QString Path() {
	return cWorkingDir() + u"tdata/hippo_games.json"_q;
}

[[nodiscard]] QJsonObject &Config() {
	static auto result = [] {
		auto file = QFile(Path());
		return file.open(QIODevice::ReadOnly)
			? QJsonDocument::fromJson(file.readAll()).object()
			: QJsonObject();
	}();
	return result;
}

void Save() {
	auto file = QSaveFile(Path());
	if (file.open(QIODevice::WriteOnly)) {
		file.write(QJsonDocument(Config()).toJson());
		file.commit();
	}
}

[[nodiscard]] QString Value(const QString &key) {
	return Config().value(key).toString();
}

void SetValue(const QString &key, const QString &value) {
	if (value.isEmpty()) {
		Config().remove(key);
	} else {
		Config().insert(key, value);
	}
	Save();
}

[[nodiscard]] QString Key(const char *prefix, not_null<UserData*> user) {
	return QString::fromLatin1(prefix) + QString::number(user->id.value);
}

[[nodiscard]] bool Russian() {
	return Lang::Id().startsWith(u"ru"_q);
}

[[nodiscard]] QString RunningGame() {
#ifdef Q_OS_WIN
	const auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snapshot == INVALID_HANDLE_VALUE) {
		return QString();
	}
	auto result = QString();
	auto entry = PROCESSENTRY32W();
	entry.dwSize = sizeof(entry);
	if (Process32FirstW(snapshot, &entry)) {
		do {
			const auto name = QString::fromWCharArray(entry.szExeFile).toLower();
			if (name == u"cs2.exe"_q) {
				result = u"CS2"_q;
			} else if (name == u"dota2.exe"_q) {
				result = u"Dota 2"_q;
			}
		} while (result.isEmpty() && Process32NextW(snapshot, &entry));
	}
	CloseHandle(snapshot);
	return result;
#else // Q_OS_WIN
	return QString();
#endif // Q_OS_WIN
}

class Watcher final {
public:
	explicit Watcher(not_null<Main::Session*> session)
	: _session(session)
	, _timer([=] { check(); }) {
		_timer.callEach(20 * crl::time(1000));
	}

	void check() {
		const auto self = _session->user();
		const auto share = !Value(Key("share", self)).isEmpty();
		const auto game = share ? RunningGame() : QString();
		if (_busy || (_known && game == _game)) {
			return;
		}
		const auto recordKey = Key("bio", self);
		const auto record = Config().value(recordKey).toObject();
		if (game.isEmpty() && record.isEmpty()) {
			_known = true;
			_game = game;
			return;
		}
		// Read the current bio first, so it is never lost.
		_busy = true;
		_session->api().request(MTPusers_GetFullUser(
			MTP_inputUserSelf()
		)).done([=](const MTPusers_UserFull &result) {
			const auto current = qs(
				result.data().vfull_user().data().vabout().value_or_empty());
			const auto ours = !record.isEmpty()
				&& (current == record.value(u"written"_q).toString());
			const auto original = ours
				? record.value(u"original"_q).toString()
				: current;
			if (game.isEmpty()) {
				if (ours) {
					write(original, game, true);
				} else {
					// The bio was changed by hand, leave it alone.
					Config().remove(recordKey);
					Save();
					finish(game);
				}
				return;
			}
			const auto text = (Russian()
				? u"🎮 Играет в %1"_q
				: u"🎮 Playing %1"_q).arg(game);
			Config().insert(recordKey, QJsonObject{
				{ u"original"_q, original },
				{ u"written"_q, text },
			});
			Save();
			write(text, game, false);
		}).fail([=] {
			_busy = false;
		}).send();
	}

private:
	void write(const QString &about, const QString &game, bool restored) {
		_session->api().request(MTPaccount_UpdateProfile(
			MTP_flags(MTPaccount_UpdateProfile::Flag::f_about),
			MTPstring(),
			MTPstring(),
			MTP_string(about)
		)).done([=] {
			_session->user()->setAbout(about);
			if (restored) {
				Config().remove(Key("bio", _session->user()));
				Save();
			}
			finish(game);
		}).fail([=] {
			_busy = false;
		}).send();
	}

	void finish(const QString &game) {
		_busy = false;
		_known = true;
		_game = game;
	}

	const not_null<Main::Session*> _session;
	base::Timer _timer;
	QString _game;
	bool _known = false;
	bool _busy = false;

};

struct Status {
	QString game;
	crl::time checked = 0;
	bool loading = false;
};

[[nodiscard]] base::flat_map<QString, Status> &Statuses() {
	static auto result = base::flat_map<QString, Status>();
	return result;
}

[[nodiscard]] rpl::event_stream<> &Stream() {
	static auto result = rpl::event_stream<>();
	return result;
}

void Get(
		const QString &method,
		QUrlQuery query,
		Fn<void(QJsonObject)> done) {
	static const auto manager = new QNetworkAccessManager();
	query.addQueryItem(u"key"_q, Value(u"key"_q));
	auto url = QUrl(u"https://api.steampowered.com/ISteamUser/"_q + method);
	url.setQuery(query);
	auto request = QNetworkRequest(url);
	request.setTransferTimeout(10000);
	const auto reply = manager->get(request);
	QObject::connect(reply, &QNetworkReply::finished, [=] {
		const auto body = reply->readAll();
		reply->deleteLater();
		done(QJsonDocument::fromJson(body).object().value(u"response"_q).toObject());
	});
}

void Finish(const QString &link, const QString &game) {
	Statuses()[link] = Status{ game, crl::now(), false };
	Stream().fire({});
}

void Summary(const QString &link, const QString &steamId) {
	auto query = QUrlQuery();
	query.addQueryItem(u"steamids"_q, steamId);
	Get(u"GetPlayerSummaries/v0002/"_q, query, [=](QJsonObject response) {
		const auto player = response.value(u"players"_q).toArray().at(0).toObject();
		Finish(link, player.value(u"gameextrainfo"_q).toString());
	});
}

[[nodiscard]] QString FindLink(not_null<UserData*> user) {
	const auto manual = Value(Key("link", user));
	const auto text = manual.isEmpty() ? user->about() : manual;
	static const auto expression = QRegularExpression(
		u"steamcommunity\\.com/(id|profiles)/([A-Za-z0-9_\\-]+)"_q);
	const auto match = expression.match(text);
	return match.hasMatch()
		? (match.captured(1) + '/' + match.captured(2))
		: QString();
}

} // namespace

void Watch(not_null<Main::Session*> session) {
	static auto watched = base::flat_set<Main::Session*>();
	if (!watched.emplace(session.get()).second) {
		return;
	}
	session->lifetime().make_state<Watcher>(session);
	session->lifetime().add([=] { watched.remove(session.get()); });
}

QString FriendStatus(not_null<UserData*> user) {
	const auto link = FindLink(user);
	if (link.isEmpty() || Value(u"key"_q).isEmpty()) {
		return QString();
	}
	auto &status = Statuses()[link];
	const auto now = crl::now();
	if (!status.loading
		&& (!status.checked || now - status.checked > 55 * crl::time(1000))) {
		status.loading = true;
		const auto parts = link.split('/');
		if (parts[0] == u"profiles"_q) {
			Summary(link, parts[1]);
		} else {
			auto query = QUrlQuery();
			query.addQueryItem(u"vanityurl"_q, parts[1]);
			Get(u"ResolveVanityURL/v0001/"_q, query, [=](QJsonObject response) {
				const auto id = response.value(u"steamid"_q).toString();
				if (id.isEmpty()) {
					Finish(link, QString());
				} else {
					Summary(link, id);
				}
			});
		}
	}
	return (now - status.checked < 180 * crl::time(1000))
		? status.game
		: QString();
}

rpl::producer<> Updates() {
	return Stream().events();
}

void ShowBox(
		not_null<Window::SessionController*> controller,
		not_null<UserData*> user) {
	controller->uiShow()->show(Box([=](not_null<Ui::GenericBox*> box) {
		const auto russian = Russian();
		const auto self = user->isSelf();
		box->setTitle(rpl::single(russian ? u"Игры"_q : u"Games"_q));
		const auto add = [&](const QString &placeholder, const QString &value) {
			return box->addRow(object_ptr<Ui::InputField>(
				box,
				st::defaultInputField,
				rpl::single(placeholder),
				value));
		};
		auto link = (Ui::InputField*)nullptr;
		if (!self) {
			link = add(
				russian ? u"Ссылка на его Steam"_q : u"Their Steam link"_q,
				Value(Key("link", user)));
		}
		auto share = (Ui::Checkbox*)nullptr;
		if (self) {
			share = box->addRow(object_ptr<Ui::Checkbox>(
				box,
				russian
					? u"Показывать мою игру в «О себе»"_q
					: u"Show my game in bio"_q,
				!Value(Key("share", user)).isEmpty(),
				st::defaultBoxCheckbox));
		}
		// The saved key is never shown again.
		const auto saved = !Value(u"key"_q).isEmpty();
		const auto key = add(
			saved
				? (russian
					? u"Ключ Steam сохранён (пусто = оставить)"_q
					: u"Steam key saved (empty = keep)"_q)
				: (russian ? u"Ключ Steam Web API"_q : u"Steam Web API key"_q),
			QString());
		box->addButton(tr::lng_settings_save(), [=] {
			if (link) {
				SetValue(Key("link", user), link->getLastText().trimmed());
			}
			if (share) {
				SetValue(Key("share", user), share->checked() ? u"1"_q : QString());
			}
			const auto entered = key->getLastText().trimmed();
			if (!entered.isEmpty()) {
				SetValue(u"key"_q, entered);
			}
			Statuses().clear();
			Stream().fire({});
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

} // namespace HippoGames
#pragma comment(lib, "dnsapi.lib")
