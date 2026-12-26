// HippoGram: private notes about people, kept only on this computer.
#pragma once

#include "settings.h" // cWorkingDir

#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSaveFile>

namespace HippoNotes {

[[nodiscard]] inline QJsonObject &All() {
	static auto result = [] {
		auto file = QFile(cWorkingDir() + u"tdata/hippo_notes.json"_q);
		return file.open(QIODevice::ReadOnly)
			? QJsonDocument::fromJson(file.readAll()).object()
			: QJsonObject();
	}();
	return result;
}

[[nodiscard]] inline QString Get(uint64 id) {
	return All().value(QString::number(id)).toString();
}

inline void Set(uint64 id, const QString &text) {
	const auto key = QString::number(id);
	if (text.isEmpty()) {
		All().remove(key);
	} else {
		All().insert(key, text);
	}
	auto file = QSaveFile(cWorkingDir() + u"tdata/hippo_notes.json"_q);
	if (file.open(QIODevice::WriteOnly)) {
		file.write(QJsonDocument(All()).toJson());
		file.commit();
	}
}

} // namespace HippoNotes
