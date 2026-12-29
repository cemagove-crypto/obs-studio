// Panel: tiempo restante y controles de los medios que están en Programa
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>

OBS_DECLARE_MODULE()

namespace {

QTimer *timer = nullptr;

void collect(obs_source_t *, obs_source_t *child, void *param)
{
	auto *list = static_cast<QStringList *>(param);
	if (!(obs_source_get_output_flags(child) & OBS_SOURCE_CONTROLLABLE_MEDIA)) {
		return;
	}
	QString uuid = QString::fromUtf8(obs_source_get_uuid(child));
	if (!list->contains(uuid)) {
		list->append(uuid);
	}
}

QString formatTime(int64_t ms)
{
	int64_t s = ms / 1000;
	return QString("%1:%2:%3")
		.arg(s / 3600, 2, 10, QChar('0'))
		.arg(s / 60 % 60, 2, 10, QChar('0'))
		.arg(s % 60, 2, 10, QChar('0'));
}

class MonitorWidget : public QWidget {
	QComboBox *combo = new QComboBox;
	QLabel *remaining = new QLabel;
	QLabel *position = new QLabel;
	QSlider *slider = new QSlider(Qt::Horizontal);
	QStringList current;

	// Devuelve una referencia que hay que liberar, o nullptr
	obs_source_t *selected()
	{
		QByteArray uuid = combo->currentData().toString().toUtf8();
		return uuid.isEmpty() ? nullptr : obs_get_source_by_uuid(uuid.constData());
	}

	template<typename F> void addButton(QHBoxLayout *row, const char *text, F action)
	{
		auto *button = new QPushButton(QString::fromUtf8(text));
		row->addWidget(button);
		connect(button, &QPushButton::clicked, this, [this, action]() {
			if (obs_source_t *source = selected()) {
				action(source);
				obs_source_release(source);
			}
		});
	}

	void refreshList()
	{
		// El canal 0 es la salida de Programa (incluye escenas anidadas y grupos)
		QStringList found;
		if (obs_source_t *program = obs_get_output_source(0)) {
			obs_source_enum_active_tree(program, collect, &found);
			obs_source_release(program);
		}
		if (found == current) {
			return;
		}
		current = found;

		QString previous = combo->currentData().toString();
		QSignalBlocker blocker(combo);
		combo->clear();
		for (const QString &uuid : found) {
			if (obs_source_t *source = obs_get_source_by_uuid(uuid.toUtf8().constData())) {
				combo->addItem(QString::fromUtf8(obs_source_get_name(source)), uuid);
				obs_source_release(source);
			}
		}
		int index = combo->findData(previous);
		if (index >= 0) {
			combo->setCurrentIndex(index);
		}
	}

public:
	MonitorWidget()
	{
		auto *layout = new QVBoxLayout(this);
		auto *row = new QHBoxLayout;
		remaining->setAlignment(Qt::AlignCenter);
		position->setAlignment(Qt::AlignCenter);
		remaining->setStyleSheet("font-size: 32px; font-weight: bold;");

		addButton(row, "⏮", [](obs_source_t *s) { obs_source_media_previous(s); });
		addButton(row, "⏯", [](obs_source_t *s) {
			obs_media_state state = obs_source_media_get_state(s);
			if (state == OBS_MEDIA_STATE_PLAYING) {
				obs_source_media_play_pause(s, true);
			} else if (state == OBS_MEDIA_STATE_PAUSED) {
				obs_source_media_play_pause(s, false);
			} else {
				obs_source_media_restart(s);
			}
		});
		addButton(row, "⏹", [](obs_source_t *s) { obs_source_media_stop(s); });
		addButton(row, "⟲", [](obs_source_t *s) { obs_source_media_restart(s); });
		addButton(row, "⏭", [](obs_source_t *s) { obs_source_media_next(s); });

		layout->addWidget(combo);
		layout->addWidget(remaining);
		layout->addWidget(slider);
		layout->addWidget(position);
		layout->addLayout(row);
		layout->addStretch();

		slider->setRange(0, 1000);
		connect(slider, &QSlider::sliderReleased, this, [this]() {
			if (obs_source_t *source = selected()) {
				int64_t duration = obs_source_media_get_duration(source);
				if (duration > 0) {
					obs_source_media_set_time(source, duration * slider->value() / 1000);
				}
				obs_source_release(source);
			}
		});
	}

	void refresh()
	{
		refreshList();
		obs_source_t *source = selected();
		setEnabled(source != nullptr);

		int64_t time = 0, duration = 0;
		if (source) {
			time = obs_source_media_get_time(source);
			duration = obs_source_media_get_duration(source);
			obs_source_release(source);
		}

		bool known = duration > 0;
		remaining->setText(known ? "-" + formatTime(qMax<int64_t>(duration - time, 0)) : "--:--:--");
		position->setText(!source ? "No hay medios en Programa"
					  : formatTime(time) + " / " + (known ? formatTime(duration) : "--:--:--"));
		slider->setEnabled(known);
		if (!slider->isSliderDown()) {
			slider->setValue(known ? int(time * 1000 / duration) : 0);
		}
	}
};

void frontendEvent(obs_frontend_event event, void *)
{
	if (event == OBS_FRONTEND_EVENT_EXIT && timer) {
		timer->stop();
	}
}

} // namespace

bool obs_module_load(void)
{
	auto *widget = new MonitorWidget;
	if (!obs_frontend_add_dock_by_id("program-media-monitor", "Medios en Programa", widget)) {
		delete widget;
		return false;
	}
	timer = new QTimer(widget);
	QObject::connect(timer, &QTimer::timeout, widget, [widget]() { widget->refresh(); });
	timer->start(200);
	obs_frontend_add_event_callback(frontendEvent, nullptr);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(frontendEvent, nullptr);
}
