
#ifndef AIRCRAFT_H
#define AIRCRAFT_H

#include <iostream>
#include <string>

// ---- данные воздушного судна и операции обслуживания 
struct AircraftInfo {
    std::string registration;
    std::string type;
    std::string airline;
    double hours = 0;
};

struct MaintenanceInfo {
    std::string name;
    std::string date;
    std::string type;
    std::string result;
};

struct MaintenanceNode {
    MaintenanceInfo info;
    MaintenanceNode* next;
};

struct AircraftNode {
    AircraftInfo info;
    AircraftNode* prev = nullptr;
    AircraftNode* next = nullptr;
    MaintenanceNode* firstOperation = nullptr;
    MaintenanceNode* lastOperation = nullptr;

    // При создании узла заполняем только данные судна.
    AircraftNode(const AircraftInfo& data) {
        info = data;
    }

    // У каждого судна своя история, поэтому копирование узла запрещено.
    AircraftNode(const AircraftNode&) = delete;
    // Запрещаем присваивание, которое скопировало бы только указатели на узлы.
    AircraftNode& operator=(const AircraftNode&) = delete;
    // Удаляет историю обслуживания судна.
    ~AircraftNode();
};

// Два префикса, 10000 сочетаний цифр и 36 последних символов.
const int REGISTRATION_COUNT = 2 * 10000 * 36;

struct AircraftList {
    // Каждая ячейка указывает на судно в списке или равна nullptr.
    AircraftNode** byNumber = new AircraftNode*[REGISTRATION_COUNT]();
    AircraftNode* head = nullptr;
    AircraftNode* tail = nullptr;

    // Создаёт пустой список с нулевыми указателями на первый и последний узлы.
    AircraftList() = default;
    // Запрещаем копирование, чтобы два списка не удалили одни и те же узлы.
    AircraftList(const AircraftList&) = delete;
    // Запрещаем присваивание, которое скопировало бы только указатели на узлы.
    AircraftList& operator=(const AircraftList&) = delete;
    // Удаляет все суда вместе с их историей.
    ~AircraftList();
};

// ---- операции со списками 
// Добавляет судно в конец списка. При неверном или повторном номере возвращает nullptr.
AircraftNode* addAircraft(AircraftList& fleet, const AircraftInfo& data);

// Отсоединяет узел и удаляет его вместе с историей обслуживания.
void deleteAircraft(AircraftList& fleet, AircraftNode* node);

// Добавляет операцию в конец истории выбранного судна.
void addMaintenance(AircraftNode* aircraft, const MaintenanceInfo& data);

// ---- консольный ввод и вывод 
// Принимает номер пункта меню. При ошибке обновляет экран. При завершении ввода возвращает -1.
int getMenuChoice(const char* title, const char* menu, int maxChoice);

// Читает поля судна. interactive включает подсказки, cancelled сообщает об отмене через :q.
bool readAircraft(std::istream& input, AircraftInfo& data, bool interactive = false, bool* cancelled = nullptr);

// Читает запись ТО. interactive включает подсказки, cancelled сообщает об отмене через :q.
bool readOperation(std::istream& input, MaintenanceInfo& data, bool interactive = false, bool* cancelled = nullptr);

// Запрашивает номер и ищет судно. Флаг cancelled отличает команду :q от отсутствия судна.
AircraftNode* findAircraftFromKeyboard(AircraftList& fleet, bool* cancelled = nullptr);

// Обновляет данные судна после проверки и возвращает true при изменении. Сохраняет историю ТО.
bool editAircraft(AircraftList& fleet, AircraftNode& node);

// Выводит основные данные одного судна в одну строку.
void printAircraft(const AircraftInfo& data);

// Показывает операции в порядке добавления или сообщает, что история пуста.
void printHistory(const AircraftNode& node);

// Выводит суда, налёт которых строго больше введённого порога.
void printAboveHours(const AircraftList& fleet);
// Вывод всех воздушных судов и истории обслуживания
void printAll(std::ostream& output, const AircraftList& fleet);

// ---- загрузка, сохранение и выход 
// Устанавливает changed после полной загрузки файла  или добавления новых воздушных судов.
void loadFromKeyboard(AircraftList& fleet, bool& changed);

// Запрашивает имя файла и сообщает путь к готовому отчёту.
bool saveFromKeyboard(const AircraftList& fleet);

// Если changed установлен, разрешает выход после сохранения или подтверждения потери данных.
bool shouldExit(const AircraftList& fleet, bool changed);

// Обрабатывает команды главного меню и следит за несохранёнными изменениями.
int runProgram();

#endif
