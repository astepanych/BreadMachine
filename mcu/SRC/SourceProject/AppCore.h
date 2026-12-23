#pragma once
#include  <Periphery/GpioDriver.h>
#include <FreeRTOS.h>
#include <task.h>
#include <portmacro.h>
#include <AdcDriver.h>
#include <DisplayDriver.h>
#include <vector>
#include <WorkModeEdit.h>
#include "typedef.h"
#include "timers.h"
#include "Uart5.h"
#include <../../../common/dataexchenge.h>
#include <globals.h>
#include <Rtc.h>
#include <log.h>
#include <WwdgManager.hpp>
#include <queue>

#define NumItemList  (7)        //!< максимальное количество строчек в списке выбора программы
#define NumItemListEdit  (5)    //!< максимальное количество строчек в редакторе программ


constexpr uint16_t xProgresStage = 17;       //!< позиция по оси x на дисплее, с которой начинает отрисовываться прогресс бар выполения программы
constexpr uint16_t yProgresStage = 175;      //!< позиция по оси y на дисплее, с которой начинает отрисовываться прогресс бар выполения программы
constexpr uint16_t hProgresStage = 60;       //!< высота прогресс бара выполения программы
constexpr uint16_t wProgresStage = 568;      //!< ширина прогресс бара выполения программы

#define SIZE_QUEUE_DAMPER   (16)

enum EventsDamper {
    CloseDamper,
    MoveDamperOnePosition,
    OpenDamper, 
    TimeoutEventDamper,
    CloseDamperTimer,
    StopDamper
};

enum IdTimers
{
	TimerDamper = 1,
    TimerTaskPeriodic
};

struct DamperControl
{
    DamperControl() {
        idEvent = targetPosition = 0;
    }
    DamperControl( uint16_t ev,  uint16_t pos) {
        idEvent = ev; targetPosition = pos;
    }
    uint16_t idEvent;
    uint32_t targetPosition;
};

enum StatesLeds
{
	LedOff,
    LedOn,
    LedBlink
};

struct StateWork {
	time_t currentTime; 
    float currentTempSensor1;
    float currentTempSensor2;
    float prevTemp;
    uint16_t newPeriodCorrect;
    uint16_t cntH2O;
    bool isWaterStart;
    bool isWaterStage2; // флаг отвечающий за номер этапа добавления воды
    int cntIntWater;
    uint16_t currentIndexProgramm;
    int cntPlaySignal;
	uint16_t m_targetTemperature;
	bool isModeIdleControlTemperature;
	uint16_t cntContolDownTemperature;

};

/**
    @enum  ePages
    @brief перечисление описывает номера страниц на дисплее
**/
enum ePages {
    PageMain           = 0, //!< стартовая страница
    PageRun            = 6, //!< страница выполнения программы
    PageSettings       = 2, //!< страница настроек
    PageMessage        = 8, //!< страница показа сообщений
    PageExternSettings = 23,//!< страница расширенных настроек
    PageWifiMenu       = 27 //!< страница настроек беспроводной сети
};

/**
    @enum  ePages
    @brief перечисление описывает номера страниц на дисплее
**/
enum eMessages {
    ProgrammEnd = 0,
    FailureTemperatureSensor1,
    FailureTemperatureSensor2,
    FailureTemperatureSensors,
    FailureWaterSensor,
    ReserveMessage,
    DoorNoClosed,
    DataWorkModeBad,//повреждены данные программы
    DamperFailure//неисправность шибера
};



/**
    @enum  eStateWifi
    @brief состояние работы беспроводной сети
**/
enum eStateWifi {
    WifiOff = 0,     //!< отключено
    WifiOn           //!< включено
};

/**
    @enum  eFailSensorTemperature
    @brief определяет маски ошибок на датчиках температуры
**/
enum eFailSensorTemperature
{
    NoFailSensorTemperature = 0,  //!< нет неисправности
    FailSensorTemperature1 =  1<<0 ,       //!< неисправен датчик 1
    FailSensorTemperature2 = 1<<1 //!< неисправен датчик 2

};

enum eInputEventPins
{
    NoEvent = 0,
    EventWater = 1<<0,
    EventDoor =  1<<1,
    EventLoad = 1 << 2,
    EventDownload = 1<<3,
    EventStart = 1<<4,
    EventDamper0 = 1<<5,
    EventRotor1 = 1<<6,
    EventRotor2 = 1<<7,
    EventRotor3 = 1<<8,
    EventStop = 1<<9,
};

constexpr uint16_t password = 2024;   //!< пароль для входа в расширенное меню Настроек

/**
    @enum  Перечисление StateRun
    @brief Определяет состояния выполнения программы выпечки
**/
enum StateRun { 
    StateRunIdle,       //!< состояние простоя
    StateRunStart,      //!< состояние начала выполения 
    StateRunWork,       //!< состояние выполнения
    StateRunStop,       //!< состояние завершения программы
    StateRunError,      //!< состояние ошибки
};
/**
    @class   AppCore
    @brief   Главный класс приложения (управление хлебопечкой)
    @details Центральная точка приложения: содержит RTOS-задачи, обработчики
             событий от дисплея и кнопок, машину состояний процесса выпечки,
             управление шибером/вентилятором/нагревом/подачей воды,
             хранение программ и глобальных параметров во Flash/EEPROM.
**/
class AppCore {
public:
	//======================================================================
	//  Жизненный цикл / синглтон
	//======================================================================
	/** @brief Конструктор: инициализирует HAL, OSAL, UI-списки и обмен,
	 *         сбрасывает состояние шибера в «неинициализировано». */
	AppCore();
	~AppCore();
	/** @brief Доступ к единственному экземпляру (Meyers singleton). */
	static AppCore &instance();

	//======================================================================
	//  Точки входа задач RTOS
	//======================================================================
	/** @brief Периодическая задача (1 Гц): основной цикл выполнения
	 *         программы выпечки. Читает температуру, диспетчеризует
	 *         обработку по stateRun, обновляет дисплей и watchdog. */
	void taskPeriodic(void *p = 0);

	/** @brief Задача опроса входных пинов (10 мс): кнопки START/STOP,
	 *         датчик двери, загрузка/выгрузка хлеба, подсветка двери. */
	void taskControlInPins(void *p = 0);

	void taskLog(void *p = 0);

	/** @brief Задача обработки пакетов от ESP (очередь queExchange):
	 *         чтение/запись программ, версия ПО, переход в загрузчик,
	 *         параметры WiFi и т.п. */
	void taskExchange(void *p = 0);

	/** @brief Задача управления шибером (приоритет +3): обрабатывает
	 *         очередь queDamper (открытие/закрытие/таймаут) и следит
	 *         за током привода через adc->value3(). */
	void taskControlDamper(void *p = 0);

	//======================================================================
	//  Обработка событий
	//======================================================================
	/** @brief Разбор пакета от дисплея: тесты пинов, правка параметров
	 *         этапа, WiFi, настройки K1/K2/периода, дата/время, пароль. */
	void parsePackDisplay(const uint16_t id, uint8_t len, uint8_t* data);

	/** @brief Обработка кода нажатой клавиши (меню, старт/стоп,
	 *         вход в тесты, редактирование программ, WiFi-меню). */
	void keyEvent(uint16_t key);

	/** @brief Колбэк таймеров FreeRTOS: таймаут шибера → событие
	 *         TimeoutEventDamper; периодический таймер → xSemPeriodic. */
	void eventTimeoutDamper(TimerHandle_t timer);

	/** @brief Положить событие в очередь шибера (безопасно из ISR). */
	void pushEventDamper(uint16_t id, uint16_t param = 0);

	/** @brief Запустить движение шибера к targetDamper: выбрать
	 *         направление, включить привод и завести таймер-таймаут. */
	void startMoveDamper();

	//======================================================================
	//  Инициализация подсистем
	//======================================================================
	/** @brief Инициализация периферии: NVIC, watchdog, UART2, GPIO,
	 *         дисплей, ADC, RTC, чтение программ, коэффициент датчика. */
	void initHal();

	/** @brief Создание таймеров FreeRTOS (шибер, периодический),
	 *         запуск initTasks и старт периодического таймера. */
	void initOsal();

	/** @brief Создание виджетов списков программ (MyList, WorkModeEdit)
	 *         и привязка их обработчиков к дисплею. */
	void initText();

	/** @brief Создание семафоров/очередей и RTOS-задач
	 *         (Period, CtrlInPins, CtrlDamper). */
	void initTasks();

	//======================================================================
	//  Хранилище (Flash / EEPROM)
	//======================================================================
	/** @brief Заполнить m_programs значением по умолчанию
	 *         («ХЛЕБ БОРОДИНСКИЙ», 3 этапа). */
	void initDefaultPrograms();

	/** @brief Прочитать программы и gParams из EEPROM (или Flash).
	 *         При неверной CRC — инициализирует значения по умолчанию. */
	void readPrograms();

	/** @brief Записать gParams и m_programs во внутренний Flash
	 *         (сектор 7), с пересчётом CRC32/CRC16. */
	void writeGlobalParams();

	/** @brief Записать m_programs в EEPROM (с заголовком MagicNumber
	 *         и числом программ) и пересчитать CRC16 каждой программы. */
	void writProgramsToEeprom();

	/** @brief Записать gParams в EEPROM с пересчётом CRC32. */
	void writeParamsToEeprom();

	/** @brief Заполнить WorkMode именем (UTF-8→CP1251), числом этапов
	 *         и этапами-заглушками (6 с, 120°C, без воды/вентилятора). */
	void fillProgram(const std::string &name, const uint16_t numStages);

	//======================================================================
	//  Отображение и UI
	//======================================================================
	/** @brief Отправить на дисплей значение прогресс-бара (0..100). */
	void updateProgressBar(uint16_t value);

	/** @brief Отрисовать полосу этапов: зелёные — пройденные,
	 *         серые — оставшиеся. Ширина этапа пропорциональна
	 *         его длительности. */
	void paintStageProgress();

	/** @brief Рассчитать X-координаты начала/конца каждого этапа
	 *         для отрисовки прогресс-бара (wList — пары begin/end). */
	void getSizeWRectangle(const WorkMode &mode, uint16_t *wList);

	/** @brief Обновить на дисплее номер этапа, воду, температуру,
	 *         вентилятор и положение шибера для текущего этапа. */
	void updateParamStage();

	/** @brief Обновить на дисплее оставшееся время этапа и общее
	 *         оставшееся время программы (мм:сс). */
	void updateTime(uint16_t sec);

	//======================================================================
	//  Управление процессом и датчиками
	//======================================================================
	/** @brief Проверить датчики температуры (порог thresholdErrorTemperature).
	 *         При изменении состояния — показать/скрыть сообщение.
	 * @return маска неисправных датчиков. */
	eFailSensorTemperature checkTemperatureSensors();

	/** @brief Вернуть корректную температуру: среднее двух датчиков,
	 *         значение исправного или -1 при отказе обоих.
	 *         В тестовом режиме дополнительно выводит сырые значения. */
	float selectTemperature();

	/** @brief Логика подачи воды: два этапа (основной и второй).
	 *         Учитывает timeoutAddWater, watertimeout, показания
	 *         счётчика импульсов датчика воды. При необнаружении
	 *         потока воды — ошибка на дисплее. */
	void addWater();

	/** @brief Опрос пинов в тестовом меню: обновляет иконки
	 *         (дверь, шибер, кнопки, датчики приводов). */
	void controlTestPins();

	//======================================================================
	//  Управление шибером
	//======================================================================
	/** @brief Привести шибер в нулевое положение (закрыть).
	 *         Машина 2: контроль по току привода (adc->value3()).
	 *         Обычная: контроль по датчику isDamperStateStart().
	 * @return false при таймауте (шибер не дошёл до 0). */
	bool moveDamperToStartPositon();

	/** @brief Включить привод на открытие (PinShiberO=1, PinShiberX=0). */
	void openDamper();

	/** @brief Включить привод на закрытие (PinShiberX=1, PinShiberO=0). */
	void closeDamper();

	//======================================================================
	//  Публичные данные
	//======================================================================
	/** @brief Текущая выполняемая (или выбранная) программа.
	 *         Копируется из m_programs в момент старта/выбора. */
	WorkMode currentWorkMode;

private:
	//======================================================================
	//  Обработчики состояний машины (StateRun)
	//======================================================================
	/** @brief Тик звуковых сигналов: при cntPlaySignal==0 запускает
	 *         звук и перезаряжает счётчик. */
	void handleSoundPlayback();

	/** @brief Простой: поддержание температуры (если не в режиме
	 *         отключения контроля), плавное снижение при переходе
	 *         в idle, мигание жёлтым LED. */
	void handleIdleState(float temperature);

	/** @brief Старт: проверка CRC программы, датчиков, двери;
	 *         инициализация шибера, сброс таймеров, запуск этапа 0.
	 * @return false — прервать тик (повторный вызов). */
	bool handleStartState(float temperature);

	/** @brief Основной рабочий цикл: инкремент таймеров, коррекция
	 *         температуры, управление вентилятором/шибером/водой,
	 *         отрисовка прогресса, обработка завершения этапа. */
	void handleWorkState(float temperature);

	/** @brief Безопасное отключение: вентиляторы, нагрев, шибер,
	 *         жёлтый LED, главное реле. */
	void handleStopAndErrorState();

	/** @brief Действия перед завершением: звук за preFinishSoundTime,
	 *         вытяжка за preFinishVentTime. */
	void handlePreFinishActions();

	/** @brief Переход к следующему этапу: сброс индексов вентилятора
	 *         и шибера, воды; при последнем этапе — StateRunStop. */
	void handleStageCompletion();

	/** @brief Управление вентилятором: по интервалам этапа выбирает
	 *         скорость (FanX1/FanX2/выкл) и продвигает индекс. */
	void handleFanControl();

	/** @brief Управление шибером: продвигает индекс по интервалам
	 *         этапа; в машине 2 ставит событие OpenDamper, в обычной —
	 *         запускает движение через PinShiberO/X. */
	void handleDamperControl();

	/** @brief Сброс состояния перед стартом: этап 0, таймеры, вода,
	 *         подсчёт commonDuration, отрисовка прогресса. */
	void initializeWorkState();

	//======================================================================
	//  Инициализация драйверов и обработчики GPIO
	//======================================================================
	/** @brief Создание GpioDriver и подписка на pinEvent. */
	void initGpio();

	/** @brief Создание DisplayDriver и подписка на newCmd. */
	void initDisplay();

	/** @brief Создание и инициализация AdcDriver. */
	void initAdc();

	/** @brief Получение Rtc::instance() и инициализация RTC. */
	void initRtc();

	/** @brief Диспетчер событий GPIO (вода → handleWaterSensorEvent,
	 *         шибер → handleDamperSensorEvent). */
	void handleGpioEvent(int pin, bool flag);

	/** @brief Датчик воды: в тестах — иконка; в работе — счётчик
	 *         импульсов, вычитание waterOneVolume каждые 2 импульса,
	 *         закрытие клапана при cntH2O<=0. */
	void handleWaterSensorEvent(bool &flag);

	/** @brief Датчик положения шибера: остановка при достижении
	 *         цели/границы (0 или 8), иначе — продолжение движения
	 *         в заданном направлении. В тестах — иконка. */
	void handleDamperSensorEvent(bool flag);

	/** @brief Утилита тестового меню: при изменении булева события
	 *         обновляет бит mask в m_stateInpinTestMenu и иконку. */
	void checkPinState(bool state, uint16_t mask, uint16_t addrIcon);

	//======================================================================
	//  Обмен данными (UART/ESP)
	//======================================================================
	/** @brief Создание очереди queExchange, задачи exch, привязка
	 *         колбэков objDataExchenge и UART5. */
	void initExchange();

	/** @brief Разбор пакета от ESP: IdSoftVersion, IdGetLog,
	 *         IdStartBootloader, IdNumPrograms, IdRead/WritePrograms,
	 *         IdDataPrograms, IdCrcPrograms, IdStartCopyPrograms. */
	void procUartData(const PackageNetworkFormat& p);

	/** @brief Первичная отправка на ESP: boot-host, SSID, пароль,
	 *         состояние WiFi. */
	void sendInitialData();

	//======================================================================
	//  Вспомогательные функции
	//======================================================================
	/** @brief ПИД-подобная коррекция температуры: раз в period секунд
	 *         включает нагрев/охлаждение (PinTemperatureUp/Down)
	 *         на delta секунд по формуле с k1/k2. */
	void correctTemperature(uint16_t targetTemp);

	/** @brief Положить код ошибки в очередь listError и зажечь иконку
	 *         ошибки на дисплее (показывается пользователю по очереди). */
	void showIconError(uint16_t codeError);

	//----------------------------------------------------------------------
	//  Машина состояний и тайминги этапов
	//----------------------------------------------------------------------
	/** @brief Текущее состояние процесса (см. enum StateRun). */
	uint16_t stateRun;

	/** @brief Номер текущего этапа в currentWorkMode.stages[]. */
	uint16_t currentStage;

	/** @brief Секунд с начала текущего этапа. */
	uint16_t stageDuration;

	/** @brief Секунд с начала всей программы. */
	uint16_t modeDuration;

	/** @brief Общая длительность программы в секундах (сумма этапов). */
	int32_t  commonDuration;

	//----------------------------------------------------------------------
	//  Индексы и таймеры управления вентилятором/шибером
	//----------------------------------------------------------------------
	/** @brief Индекс текущей настройки вентилятора в stages[].fan[]. */
	uint16_t m_currentIndexFan;

	/** @brief Суммарная длительность интервалов вентилятора, уже
	 *         отработанных (для расчёта следующего переключения). */
	uint16_t m_currentIntervalFanDuration;

	/** @brief Индекс текущей настройки шибера в stages[].damper[]. */
	uint16_t m_currentIndexDamper;

	/** @brief Суммарная длительность интервалов шибера, уже
	 *         отработанных. */
	uint16_t m_prevsIntervalsDamperDuration;

	//----------------------------------------------------------------------
	//  Физическое состояние шибера
	//----------------------------------------------------------------------
	/** @brief Текущая позиция шибера (0..8). 0xFFFF — не инициализировано. */
	uint32_t m_stateDamper;

	/** @brief Целевая позиция шибера (куда сейчас едем). */
	uint32_t  targetDamper;

	/** @brief Направление движения: +1 — открытие, -1 — закрытие,
	 *         0 — стоим. */
	int16_t  m_signedStateDamper;

	//----------------------------------------------------------------------
	//  Состояние рабочего процесса (см. struct StateWork)
	//----------------------------------------------------------------------
	/** @brief Показания датчиков, счётчики воды, индексы, счётчик
	 *         звука, целевая температура, режимы idle-контроля. */
	StateWork m_statesWork;

	//----------------------------------------------------------------------
	//  Программы выпечки и UI-виджеты
	//----------------------------------------------------------------------
	/** @brief Список программ выпечки (читается/пишется в хранилище). */
	std::vector<WorkMode> m_programs;

	/** @brief Виджет списка выбора программ на главном экране. */
	MyList *lstPrograms;

	/** @brief Виджет редактора программ (этапы, вода, вентилятор…). */
	WorkModeEdit *lstProgramsEdit;

	/** @brief Указатель на активный виджет (для диспетчеризации
	 *         keyEvent и changeParams). */
	Widget *p_widget;

	//----------------------------------------------------------------------
	//  Глобальные параметры (см. struct RomParams)
	//----------------------------------------------------------------------
	/** @brief Хранимые параметры: k1/k2/period, таймаут воды, объём
	 *         импульса, WiFi SSID/пароль/состояние, звук, громкость,
	 *         коэффициент датчика температуры, CRC32. */
	RomParams gParams;

	//----------------------------------------------------------------------
	//  Навигация по страницам дисплея
	//----------------------------------------------------------------------
	/** @brief Текущая страница (получается от дисплея). */
	uint16_t currentPage;

	/** @brief Страница, на которую нужно переключиться (например,
	 *         PageWifiMenu перед запросом AddrCurrentPage). */
	uint16_t newPage;

	/** @brief Страница настроек, из которой пришли (для возврата). */
	uint16_t m_pageSettings{PageSettings};

	/** @brief Страница, на которую вернуться после настроек
	 *         (PageMain или PageRun). */
	uint16_t m_pageExitSettings;

	//----------------------------------------------------------------------
	//  Диагностика, тесты, ошибки
	//----------------------------------------------------------------------
	/** @brief Текущая маска неисправных датчиков температуры. */
	eFailSensorTemperature stateTemperatureSensor{NoFailSensorTemperature};

	/** @brief Флаг тестового меню (опрос пинов и сырых датчиков). */
	bool     isMenuTests{false};

	/** @brief Битовая маска активных событий в тестовом меню. */
	int      m_stateInpinTestMenu;

	/** @brief Счётчик миганий жёлтого LED (тики по 1 с). */
	int16_t  timeBlinkYellow{0};

	/** @brief Код последней показанной ошибки (0x5555 — «есть очередь»). */
	uint16_t m_ErrorCode{0};

	/** @brief Очередь кодов ошибок для показа пользователю. */
	std::queue<uint16_t> listError;

	/** @brief Индекс программы при приёме её от ESP. */
	uint16_t indexProgramms;

	/** @brief Смещение принятых байт программы при приёме от ESP. */
	uint16_t indexProgrammsData;

	//----------------------------------------------------------------------
	//  Аппаратные драйверы и менеджеры
	//----------------------------------------------------------------------
	GpioDriver    *gpio; //!< драйвер GPIO (пины, кнопки, датчики, LED)
	AdcDriver     *adc; //!< драйвер ADC (два датчика температуры, ток шибера)
	DisplayDriver *display; //!< драйвер дисплея (команды, страницы, звук)
	Rtc           *m_rtc; //!< RTC (время/дата)
	IwdgManager   *m_wwdg{nullptr}; //!< менеджер независимого watchdog

	//----------------------------------------------------------------------
	//  Примитивы RTOS (очереди, семафоры, таймеры)
	//----------------------------------------------------------------------
	/** @brief Бинарный семафор: тик периодической задачи. */
	xSemaphoreHandle xSemPeriodic;

	xSemaphoreHandle xSemTaskLog;

	/** @brief Очередь пакетов от ESP (→ taskExchange). */
	xQueueHandle     queExchange;

	/** @brief Очередь событий шибера (→ taskControlDamper). */
	xQueueHandle     queDamper;

	/** @brief Бинарный семафор: пробуждение задачи шибера. */
	xSemaphoreHandle xSemTaskCtrlDamper;

	/** @brief Таймер-таймаут движения шибера (однократный). */
	xTimerHandle     timerDamper;

	/** @brief Периодический таймер 1 Гц (→ xSemPeriodic). */
	xTimerHandle     timerPeriodic;

	//----------------------------------------------------------------------
	//  Дескрипторы задач и статус их создания
	//----------------------------------------------------------------------
	BaseType_t   xReturned; //!< результат последнего xTaskCreate
	TaskHandle_t xHandle                = NULL; //!< задача Period
	TaskHandle_t xHandlePull            = NULL; //!< задача CtrlInPins
	TaskHandle_t xHandleExchange        = NULL; //!< задача exch
	TaskHandle_t xHandleTaskCtrlDamper  = NULL; //!< задача CtrlDamper
	TaskHandle_t xHandleLog            = NULL; //!< задача CtrlInPins

	//----------------------------------------------------------------------
	//  Буферы
	//----------------------------------------------------------------------
	/** @brief Универсальный буфер для формирования пакетов дисплею
	 *         (например, для CmdDateTime и CmdPaintFillRectangle). */
	uint8_t helperBuf[256];

	//----------------------------------------------------------------------
	//  Константы (тюнинг и пороги)
	//----------------------------------------------------------------------
	/** @brief Индексы иконок WiFi на дисплее: [WifiOff, WifiOn]. */
	const uint16_t iconIndexWifi[2] = {3, 2};

	/** @brief Порог ошибки датчика температуры (ADC). */
	const float thresholdErrorTemperature = 330;

	/** @brief Максимальный таймаут перемещения шибера, мс (30 с для M2). */
	const uint32_t timeoutMoveAllDamper = 45000;

	/** @brief Задержка после команды сброса дисплея, мс. */
	const int delayAfterResetDisplay = 1800;

	/** @brief За сколько секунд до конца играть звук завершения. */
	const int preFinishSoundTime = 40;

	/** @brief За сколько секунд до конца включить вытяжку. */
	const int preFinishVentTime = 300;

	/** @brief Порог среднего значения тока шибера (обнаружение
	 *         блокировки/упора по току в машине 2). */
	const float avgBlock = 0.5;
};









