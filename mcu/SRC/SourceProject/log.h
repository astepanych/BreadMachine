#pragma once
#include <stdint.h>
#include <stddef.h>
#include <FreeRTOS.h>
#include <task.h>
#include <queue.h>
#include "semphr.h"
#include <portmacro.h>
#include <stm32f4xx_flash.h>



/**
 * Максимальная длина одной форматированной строки (включая '\0').
 * Подбирается по стеку задачи-логгера. По умолчанию 128 байт —
 * разумный компромисс для STM32F4.
 * Можно переопределить через -DLOG_FMT_BUF_SIZE=... в настройках проекта.
 */
#ifndef LOG_FMT_BUF_SIZE
#define LOG_FMT_BUF_SIZE 128
#endif

/**
 * @class LOG
 * @brief Потокобезопасный кольцевой буфер логов (singleton).
 *
 * Хранит до BUF_SIZE байт логов в кольцевом буфере (ring buffer).
 * Доступ защищён бинарным семафором FreeRTOS.
 * Продюсеры вызывают log(), потребители — getLogBuf()/getLogBufLength().
 *
 * @note BUF_SIZE должен быть степенью двойки (проверяется static_assert).
 *       При переполнении затираются самые старые данные. Один слот
 *       всегда остаётся «пустым» (см. BUF_SIZE-1), чтобы отличить
 *       полный буфер от пустого.
 */
class LOG {
public:
	/// Размер кольцевого буфера (степень двойки).
	static constexpr uint16_t BUF_SIZE = 4096;

	/// Глобальный экземпляр (Meyers singleton).
	static LOG &instance();

	/**
 * @brief Записать строку в буфер с временной меткой и CRLF.
 *
 * Формат записи:  "<YYYY-MM-DD HH:MM:SS> <msg>\n\r"
 *
 * Временная метка берётся из getDateTimeString() (контракт: 19
 * символов + '\0'). Если функция вернула nullptr, запись идёт
 * без метки и без пробела-разделителя.
 *
 * @param msg Нуль-терминированная строка. nullptr или пустая
 *            строка игнорируются.
 *
 * @note Если итоговая строка не помещается — берутся последние
 *       доступные символы из msg, метка сохраняется целиком.
 *       Одна запись занимает не более (BUF_SIZE - 1) байт:
 *       сохраняется инвариант «один свободный слот».
 */
	void log(const char *msg);

	/**
     * @brief printf-подобная запись в буфер.
     * @param fmt  Формат-строка (см. стандартный printf).
     * @param ...  Аргументы формата.
     *
     * Результат форматируется во внутренний стековый буфер
     * размером LOG_FMT_BUF_SIZE. Если строка длиннее — она
     * обрезается (обрезанная часть не логируется).
     *
     * Требования к стеку задачи: +LOG_FMT_BUF_SIZE байт.
     */
	void logf(const char *fmt, ...)
	    __attribute__((format(printf, 2, 3))); // gcc/clang: проверка формата

	/**
	 * @brief Прочитать не более len байт из буфера.
	 * @param len   Максимум байт (если > BUF_SIZE — ограничивается).
	 * @param data  Приёмник (минимум min(len, BUF_SIZE) байт).
	 * @return Количество реально прочитанных байт.
	 */
	uint16_t getLogBuf(uint16_t len, uint8_t *data);

	/// Количество доступных для чтения байт.
	uint16_t getLogBufLength();

	/// Сбросить буфер (индексы в 0).
	void eraseLog();

	// Singleton: запрет копирования/присваивания.
	LOG(const LOG &)            = delete;
	LOG &operator=(const LOG &) = delete;

private:
	LOG();
	~LOG();

	xSemaphoreHandle xSem{nullptr}; ///< Семафор защиты буфера
	uint16_t indexFill{0}; ///< Индекс записи  (0..BUF_SIZE-1)
	uint16_t indexProc{0}; ///< Индекс чтения   (0..BUF_SIZE-1)
	uint8_t  bufLog[BUF_SIZE] {}; ///< Хранилище логов
};
/**
 * Удобный макрос: LOGF("temp=%d", t) == LOG::instance().logf("temp=%d", t).
 * Требует, чтобы аргументы были корректны для printf.
 */
#define LOGF(...) LOG::instance().logf(__VA_ARGS__)