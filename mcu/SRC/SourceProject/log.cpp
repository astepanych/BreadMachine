#include "log.h"
#include <string.h>
#include <stdarg.h>
#include <stdio.h>
#include <Rtc.h>

// Инварианты времени компиляции.
static_assert((LOG::BUF_SIZE & (LOG::BUF_SIZE - 1)) == 0,
	"LOG::BUF_SIZE must be a power of two");
static_assert(LOG::BUF_SIZE <= 0xFFFF,
	"LOG::BUF_SIZE must fit into uint16_t");

/* ===================== Жизненный цикл ===================== */

LOG::LOG() {
	xSem = xSemaphoreCreateBinary();
	configASSERT(xSem != nullptr); // нехватка heap -> assertion
	xSemaphoreGive(xSem); // буфер изначально свободен
}

LOG::~LOG() {
	if (xSem != nullptr) {
		vSemaphoreDelete(xSem);
		xSem = nullptr;
	}
}

LOG &LOG::instance() {
	static LOG obj; // потокобезопасно в C++11+
	return obj;
}

/* ===================== Запись ===================== */

void LOG::log(const char *msg) {
	if (msg == nullptr) {
		return;
	}

	const size_t rawLen = strlen(msg);
	if (rawLen == 0) {
		return;
	}

	// --- Временная метка -------------------------------------------------
	// Контракт getDateTimeString(): 19 символов + '\0' (20 байт).
	// Если по какой-то причине вернулся nullptr — работаем без метки
	// (graceful degradation, лог всё равно не теряем).
	const char *ts     = Rtc::instance().getDateTimeString();
	uint16_t    tsLen  = (ts != nullptr) ? (uint16_t)strlen(ts) : 0;

	// Страховка от нарушения контракта: даже если кто-то вернёт
	// длинную строку, не даём метке съесть весь буфер.
	constexpr uint16_t MAX_TS_LEN = 32;
	if (tsLen > MAX_TS_LEN) {
		tsLen = MAX_TS_LEN;
	}

	// Пробел-разделитель добавляем только когда метка реально есть.
	const uint16_t sepLen = (tsLen > 0) ? 1 : 0;

	// --- Расчёт бюджета --------------------------------------------------
	// Инвариант: один слот всегда свободен (чтобы полный буфер
	// отличался от пустого). CRLF = 2 байта.
	const uint16_t overhead   = tsLen + sepLen + 2 + 1; // +1 — «пустой слот»
	const uint16_t maxPayload = (BUF_SIZE > overhead)
	                            ? (uint16_t)(BUF_SIZE - overhead) : 0;

	// Усечение: берём хвост msg, чтобы не потерять конец сообщения.
	const uint16_t len = (rawLen > maxPayload) ? maxPayload
	                                           : (uint16_t)rawLen;
	const char *src    = (rawLen > maxPayload)
	                     ? (msg + (rawLen - maxPayload)) : msg;

	const uint16_t totalLen = tsLen + sepLen + len + 2; // +2 = CRLF

	// --- Запись под семафором --------------------------------------------
	xSemaphoreTake(xSem, portMAX_DELAY);

	const uint16_t used      = (indexFill - indexProc) & (BUF_SIZE - 1);
	const uint16_t freeSlots = (BUF_SIZE - 1) - used;

	// Переполнение — сдвигаем indexProc, затирая самые старые данные.
	if (totalLen > freeSlots) {
		indexProc = (indexProc + (totalLen - freeSlots)) & (BUF_SIZE - 1);
	}

	// Мини-хелпер: побайтовая запись с заворотом.
	// Используем для коротких блоков (ts, ' ', CRLF) — короче и без ветвлений.
	auto putByte = [this](uint8_t b) {
		bufLog[indexFill] = b;
		indexFill = (indexFill + 1) & (BUF_SIZE - 1);
	};

	// 1) Временная метка
	for (uint16_t i = 0; i < tsLen; ++i) {
		putByte((uint8_t)ts[i]);
	}

	// 2) Разделитель
	if (sepLen) {
		putByte(' ');
	}

	// 3) Сообщение (длинное — используем memcpy с учётом заворота)
	if (len > 0) {
		const uint16_t firstPart = BUF_SIZE - indexFill;
		if (len <= firstPart) {
			memcpy(&bufLog[indexFill], src, len);
			indexFill = (indexFill + len) & (BUF_SIZE - 1);
		}
		else {
			memcpy(&bufLog[indexFill], src, firstPart);
			indexFill = (indexFill + firstPart) & (BUF_SIZE - 1);
			memcpy(&bufLog[indexFill], src + firstPart, len - firstPart);
			indexFill = (indexFill + (len - firstPart)) & (BUF_SIZE - 1);
		}
	}

	// 4) Завершающая пара
	putByte('\n');
	putByte('\r');

	xSemaphoreGive(xSem);
}

/* ===================== printf-подобная запись ===================== */

void LOG::logf(const char *fmt, ...) {
	if (fmt == nullptr) {
		return;
	}

	// Временный буфер на стеке — без malloc и без удержания семафора
	// во время форматирования.
	char tmp[LOG_FMT_BUF_SIZE];

	va_list ap;
	va_start(ap, fmt);
	// vsnprintf всегда нуль-терминирует, если size > 0.
	// Возврат: сколько символов БЫЛО БЫ записано (без '\0').
	const int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);

	if (n <= 0) {
		return;                     // ошибка форматирования / пустая строка
	}

	// Если n >= sizeof(tmp) — строка была обрезана,
	// но tmp уже корректно нуль-терминирован. Логируем что уместилось.
	// (При желании тут можно добавить маркер "...", см. ниже.)
	log(tmp);
}

/* ===================== Чтение ===================== */

uint16_t LOG::getLogBuf(uint16_t len, uint8_t *data) {
	if (data == nullptr || len == 0) {
		return 0;
	}
	if (len > BUF_SIZE) {
		len = BUF_SIZE;
	}

	xSemaphoreTake(xSem, portMAX_DELAY);

	const uint16_t available = (indexFill - indexProc) & (BUF_SIZE - 1);
	const uint16_t toRead    = (len < available) ? len : available;

	// memcpy двумя блоками при пересечении конца буфера.
	const uint16_t firstPart = BUF_SIZE - indexProc;
	if (toRead <= firstPart) {
		memcpy(data, &bufLog[indexProc], toRead);
	}
	else {
		memcpy(data, &bufLog[indexProc], firstPart);
		memcpy(data + firstPart, &bufLog[0], toRead - firstPart);
	}
	indexProc = (indexProc + toRead) & (BUF_SIZE - 1);

	xSemaphoreGive(xSem);
	return toRead;
}

uint16_t LOG::getLogBufLength() {
	xSemaphoreTake(xSem, portMAX_DELAY);
	const uint16_t len = (indexFill - indexProc) & (BUF_SIZE - 1);
	xSemaphoreGive(xSem);
	return len;
}

/* ===================== Управление ===================== */

void LOG::eraseLog() {
	xSemaphoreTake(xSem, portMAX_DELAY);
	indexFill = 0;
	indexProc = 0;
	xSemaphoreGive(xSem);
}