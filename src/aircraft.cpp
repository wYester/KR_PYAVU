#include "aircraft.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iostream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

using namespace std;

// Команду отмены нельзя использовать как регистрационный номер.
const char CANCEL_COMMAND[] = ":q";

//  Двусвязный список судов и односвязные списки операций


// Возвращает индекс от 0 до 719999 или -1 при неверном формате.
int getIndex(const string& number) {
    if (number.size() != 8 || number[0] != 'R' || number[2] != '-') return -1;
    if (number[1] != 'A' && number[1] != 'F') return -1;

    // Для RF отводится вторая половина массива.
    int prefix = (number[1] == 'F') ? 1 : 0;
    int digits = 0;
    for (int i = 3; i <= 6; ++i) {
        if (number[i] < '0' || number[i] > '9') return -1;
        digits = digits * 10 + (number[i] - '0');
    }

    // Цифры занимают позиции 0–9, латинские буквы — 10–35.
    char symbol = number[7];
    int last;
    if (symbol >= '0' && symbol <= '9') last = symbol - '0';
    else if (symbol >= 'A' && symbol <= 'Z') last = 10 + (symbol - 'A');
    else return -1;

    return (prefix * 10000 + digits) * 36 + last;
}

// Поиск по номеру без обхода двусвязного списка.
AircraftNode* findAircraft(AircraftList& fleet, const string& registration) {
    int index = getIndex(registration);
    if (index < 0) return nullptr;
    return fleet.byNumber[index];
}

// Присоединить узел к концу списка судов.
void linkLast(AircraftList& fleet, AircraftNode* node) {
    fleet.byNumber[getIndex(node->info.registration)] = node;
    node->prev = fleet.tail;
    node->next = nullptr;
    if (fleet.tail) {
        fleet.tail->next = node;
    } else {
        fleet.head = node;
    }
    fleet.tail = node;
}

// Общая проверка для ручного ввода и обоих форматов файла.
AircraftNode* addAircraft(AircraftList& fleet, const AircraftInfo& data) {
    int index = getIndex(data.registration);
    if (index < 0 || fleet.byNumber[index]) return nullptr;
    AircraftNode* node = new AircraftNode(data);
    linkLast(fleet, node);
    return node;
}

// Добавляет операцию в конец истории выбранного судна.
void addMaintenance(AircraftNode* aircraft, const MaintenanceInfo& data) {
    MaintenanceNode* node = new MaintenanceNode{data, nullptr};
    if (aircraft->lastOperation) {
        aircraft->lastOperation->next = node;
    } else {
        aircraft->firstOperation = node;
    }
    aircraft->lastOperation = node;
}

// Отсоединить узел. Он остаётся в памяти и может быть перенесён в другой список.
void unlinkAircraft(AircraftList& fleet, AircraftNode* node) {
    fleet.byNumber[getIndex(node->info.registration)] = nullptr;
    if (node->prev) {
        node->prev->next = node->next;
    } else {
        fleet.head = node->next;
    }
    if (node->next) {
        node->next->prev = node->prev;
    } else {
        fleet.tail = node->prev;
    }
}

// Отсоединяет узел и удаляет его вместе с историей обслуживания.
void deleteAircraft(AircraftList& fleet, AircraftNode* node) {
    unlinkAircraft(fleet, node);
    delete node;
}

// Деструктор судна освобождает все записи его истории обслуживания.
AircraftNode::~AircraftNode() {
    while (firstOperation) {
        MaintenanceNode* current = firstOperation;
        firstOperation = firstOperation->next;
        delete current;
    }
}

// Деструктор списка по очереди удаляет все воздушные суда.
AircraftList::~AircraftList() {
    while (head) deleteAircraft(*this, head);
    delete[] byNumber;
}

// Перенести узлы вместе с историей. Повторные номера пропускаются.
long long appendAircraft(AircraftList& fleet, AircraftList& source, long long& skipped) {
    long long added = 0;
    skipped = 0;
    while (source.head) {
        AircraftNode* node = source.head;
        if (findAircraft(fleet, node->info.registration)) {
            deleteAircraft(source, node);
            ++skipped;
        } else {
            unlinkAircraft(source, node);
            linkLast(fleet, node);
            ++added;
        }
    }
    return added;
}

// Временный список получит старые данные и освободит их при выходе из функции.
void swapLists(AircraftList& fleet, AircraftList& loaded) {
    AircraftNode* head = fleet.head;
    AircraftNode* tail = fleet.tail;
    fleet.head = loaded.head;
    fleet.tail = loaded.tail;
    loaded.head = head;
    loaded.tail = tail;

    // Индекс перемещается вместе с узлами при замене списка.
    AircraftNode** index = fleet.byNumber;
    fleet.byNumber = loaded.byNumber;
    loaded.byNumber = index;
}


//  Проверка ввода и меню


// Удаляет пробелы, табуляцию и возврат каретки по краям строки.
void trim(string& line) {
    string::size_type start = line.find_first_not_of(" \t\r");
    if (start == string::npos) {
        line.clear();
    } else {
        line = line.substr(start, line.find_last_not_of(" \t\r") - start + 1);
    }
}

// Проверяет длину и диапазон байтов каждого символа UTF-8.
bool validUtf8(const string& text) {
    size_t i = 0;
    while (i < text.size()) {
        unsigned char first = text[i++];
        if (first == 0) return false;  // Нулевой байт обрывает путь к файлу.
        if (first < 0x80) continue;
        if (first < 0xC2 || first > 0xF4) return false;

        int remaining = 1;
        if (first >= 0xE0) remaining = 2;
        if (first >= 0xF0) remaining = 3;
        if (i == text.size()) return false;

        // Исключаем избыточные кодировки, суррогаты и коды выше U+10FFFF.
        unsigned char second = text[i];
        if (first == 0xE0 && second < 0xA0) return false;
        if (first == 0xED && second > 0x9F) return false;
        if (first == 0xF0 && second < 0x90) return false;
        if (first == 0xF4 && second > 0x8F) return false;

        for (int j = 0; j < remaining; ++j) {
            if (i == text.size()) return false;
            unsigned char next = text[i++];
            if (next < 0x80 || next > 0xBF) return false;
        }
    }
    return true;
}

#ifdef _WIN32
// Консоль Windows отдаёт UTF-16. Переводим в UTF-8 только целую строку.
bool readWindowsLine(HANDLE console, string& line) {
    cout.flush();
    wstring text;
    wchar_t buffer[256];
    DWORD count;
    do {
        if (!ReadConsoleW(console, buffer, 256, &count, nullptr) || count == 0) {
            cin.setstate(ios::eofbit | ios::failbit);
            return false;
        }
        text.append(buffer, count);
    } while (text.back() != L'\n');

    text.pop_back();
    if (!text.empty() && text.back() == L'\r') text.pop_back();
    if (!text.empty() && text[0] == 26) {  // Ctrl+Z завершает ввод.
        cin.setstate(ios::eofbit | ios::failbit);
        return false;
    }
    line.clear();
    if (text.empty()) return true;
    int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                                     text.size(), nullptr, 0, nullptr, nullptr);
    line.resize(length);
    if (length == 0 || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(),
                                             text.size(), &line[0], length, nullptr, nullptr)) {
        // Пустая строка вызовет повторный запрос, не завершая сеанс.
        line.clear();
    }
    return true;
}
#endif

// Читаем консоль Windows отдельно. Для файлов и перенаправленного ввода оставляем getline.
bool readLine(istream& input, string& line) {
#ifdef _WIN32
    if (&input == &cin) {
        HANDLE console = GetStdHandle(STD_INPUT_HANDLE);
        DWORD mode;
        if (GetConsoleMode(console, &mode)) return readWindowsLine(console, line);
    }
#endif
    return bool(getline(input, line));
}

// Читает непустое поле. Если передан cancelled, команда :q устанавливает этот флаг и прерывает ввод.
bool readText(istream& input, string& value, const char* prompt = nullptr, bool* cancelled = nullptr) {
    while (true) {
        if (prompt) cout << prompt;
        if (!readLine(input, value)) return false;
        if (!validUtf8(value)) {
            if (!prompt) return false;
            cout << "Некорректная строка UTF-8. Повторите ввод.\n";
            continue;
        }

        trim(value);
        if (cancelled && value == CANCEL_COMMAND) {
            *cancelled = true;
            return false;
        }
        if (!value.empty()) return true;
        if (!prompt) return false;
        cout << "Поле не может быть пустым.\n";
    }
}

// Читает целое количество записей и проверяет переполнение до умножения на 10.
bool parseNumber(const string& line, long long& value) {
    string::size_type pos = line.find_first_not_of(" \t\r\n\f\v");
    if (pos == string::npos) return false;

    bool negative = line[pos] == '-';  // Знак минус допустим только для нуля.
    if (negative || line[pos] == '+') ++pos;
    if (pos == line.size()) return false;

    const long long maxValue = 9223372036854775807LL;
    long long number = 0;
    for (; pos < line.size(); ++pos) {
        if (line[pos] < '0' || line[pos] > '9') return false;
        int digit = line[pos] - '0';
        if (number > (maxValue - digit) / 10) return false;
        number = number * 10 + digit;
    }

    if (negative && number != 0) return false;
    value = number;
    return true;
}

// Принимает конечный неотрицательный налёт. Проверяет, что разобрана вся строка.
bool parseNumber(const string& line, double& value) {
    const char* start = line.c_str();
    char* end = nullptr;
    value = strtod(start, &end);
    if (end == start || end != start + line.size()
        || line.find_first_of("xX") != string::npos || !isfinite(value) || value < 0) {
        return false;
    }

    if (value == 0) {
        // Ненулевая цифра до показателя степени означает, что число округлилось до нуля.
        string::size_type exponent = line.find_first_of("eE");
        string::size_type nonZeroDigit = line.find_first_of("123456789");
        if (nonZeroDigit < exponent) return false;

        value = 0;
    }
    return true;
}

// Целые числа служат счётчиками записей в файле.
bool readNumber(istream& input, long long& value) {
    string line;
    return readText(input, line) && parseNumber(line, value);
}

// Дробные числа используются для налёта и порога поиска.
// При вводе :q через cancelled сообщаем об отмене, если этот флаг передан.
bool readNumber(istream& input, double& value, const char* prompt, bool* cancelled = nullptr) {
    string line;
    while (readText(input, line, prompt, cancelled)) {
        if (parseNumber(line, value)) return true;
        if (!prompt) break;
        cout << "Введите неотрицательное число в указанном формате.\n";
    }
    return false;
}

// Проверяет формат ДД.ММ.ГГГГ и число дней в указанном месяце.
bool isValidDate(const string& date) {
    if (date.size() != 10 || date[2] != '.' || date[5] != '.') return false;
    for (string::size_type i = 0; i < date.size(); ++i) {
        if (i != 2 && i != 5 && (date[i] < '0' || date[i] > '9')) return false;
    }

    int day = stoi(date.substr(0, 2));
    int month = stoi(date.substr(3, 2));
    int year = stoi(date.substr(6, 4));
    if (year == 0 || month < 1 || month > 12 || day < 1) return false;

    const int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    bool leap = year % 400 == 0 || (year % 4 == 0 && year % 100 != 0);  // В високосном году в феврале 29 дней.
    int maxDay = daysInMonth[month - 1];
    if (month == 2 && leap) maxDay = 29;
    return day <= maxDay;
}

// При ошибке даты повторяет запрос с клавиатуры. При чтении файла возвращает false.
// Переданный флаг cancelled позволяет выйти из поля даты по команде :q.
bool readDate(istream& input, string& date, const char* prompt, bool* cancelled) {
    while (readText(input, date, prompt, cancelled)) {
        if (isValidDate(date)) return true;
        if (!prompt) break;
        cout << "Введите существующую дату в формате ДД.ММ.ГГГГ.\n";
    }
    return false;
}

const char REGISTRATION_PROMPT[] = "Регистрационный номер (RA- или RF-, 4 цифры и цифра или A-Z, например RA-0001G): ";
const char FILE_PATH_PROMPT[] = "Путь к текстовому файлу (например aircraft.txt): ";

// Для клавиатуры повторяем запрос, для файла прерываем загрузку при ошибке.
bool readRegistration(istream& input, string& number, const char* prompt, bool* cancelled) {
    while (readText(input, number, prompt, cancelled)) {
        if (getIndex(number) >= 0) return true;
        if (!prompt) return false;
        cout << "Неверный формат номера. Примеры допустимых номеров — RA-73032 и RF-0001G.\n";
    }
    return false;
}

// При interactive = true возвращает подсказку для клавиатуры, иначе возвращает nullptr.
const char* fieldPrompt(bool interactive, const char* text) {
    if (interactive) return text;
    return nullptr;
}

// Читает поля судна. interactive включает подсказки, cancelled сообщает об отмене через :q.
bool readAircraft(istream& input, AircraftInfo& data, bool interactive, bool* cancelled) {
    const char* prompt = fieldPrompt(interactive, REGISTRATION_PROMPT);
    if (!readRegistration(input, data.registration, prompt, cancelled)) return false;

    prompt = fieldPrompt(interactive, "Тип воздушного судна (текст, например Boeing 737-800): ");
    if (!readText(input, data.type, prompt, cancelled)) return false;

    prompt = fieldPrompt(interactive, "Авиакомпания (текст, например Авиакомпания Север): ");
    if (!readText(input, data.airline, prompt, cancelled)) return false;

    prompt = fieldPrompt(interactive, "Налёт в часах (неотрицательное число, дробная часть через точку, например 1250.5): ");
    if (!readNumber(input, data.hours, prompt, cancelled)) return false;

    return true;
}

// Читает запись ТО. interactive включает подсказки, cancelled сообщает об отмене через :q.
bool readOperation(istream& input, MaintenanceInfo& data, bool interactive, bool* cancelled) {
    const char* prompt = fieldPrompt(interactive, "Наименование операции (текст, например Проверка связи): ");
    if (!readText(input, data.name, prompt, cancelled)) return false;

    prompt = fieldPrompt(interactive, "Дата выполнения (ДД.ММ.ГГГГ, например 29.02.2024): ");
    if (!readDate(input, data.date, prompt, cancelled)) return false;

    prompt = fieldPrompt(interactive, "Вид обслуживания (текст, например Плановое): ");
    if (!readText(input, data.type, prompt, cancelled)) return false;

    prompt = fieldPrompt(interactive, "Результат выполнения (текст, например Исправно): ");
    if (!readText(input, data.result, prompt, cancelled)) return false;

    return true;
}

// Очищает консоль перед повторным выводом главного меню.
void clearScreen() {
    #ifdef _WIN32
        system("cls");
    #else
        system("clear");
    #endif
}

// Получение номера пункта главного меню
int getMenuChoice(const char* title, const char* menu, int maxChoice) {
    string line;

    while (true) {
        cout << title << menu;
        cout << "  Выберите действие (целое число от 0 до "
             << maxChoice << "): ";

        if (!readLine(cin, line)) return -1;

        if (!line.empty() && line.back() == '\r')
            line.pop_back();

        // Проверка соответствия существующим пунктам меню
        for (int choice = 0; choice <= maxChoice; ++choice) {
            if (line == to_string(choice))
                return choice;
        }

        // Очистка экрана при некорректном вводе
        clearScreen();
    }
}

// Повторяет запрос до выбора пункта в заданном диапазоне или конца ввода.
int getSubmenuChoice(const char* title, const char* menu, int minChoice, int maxChoice) {
    string prompt = "  Выберите действие (целое число от " + to_string(minChoice) + " до " + to_string(maxChoice) + "): ";
    string line;
    while (true) {
        cout << title << menu;
        if (!readText(cin, line, prompt.c_str())) return -1;

        long long number;
        if (!parseNumber(line, number)) {
            cout << "  Введите неотрицательное целое число.\n";
        } else if (number >= minChoice && number <= maxChoice) {
            return number;
        } else {
            cout << "  Такого пункта меню нет.\n";
        }
    }
}

// Запрашивает подтверждение. Только Y или y разрешают действие.
bool confirm(const char* prompt) {
    string answer;
    while (readText(cin, answer, prompt)) {
        if (answer == "Y" || answer == "y") return true;
        if (answer == "N" || answer == "n") return false;
        cout << "Введите Y для подтверждения или N для отмены.\n";
    }
    return false;
}


//  Поиск, изменение и вывод


// Запрашивает номер и ищет судно. Флаг cancelled отличает команду :q от отсутствия судна.
AircraftNode* findAircraftFromKeyboard(AircraftList& fleet, bool* cancelled) {
    string registration;
    if (!readRegistration(cin, registration, REGISTRATION_PROMPT, cancelled)) return nullptr;

    AircraftNode* node = findAircraft(fleet, registration);
    if (!node) cout << "Воздушное судно не найдено.\n";
    return node;
}

// Выводит основные данные одного судна в одну строку.
void printAircraft(const AircraftInfo& data) {
    cout << data.registration << " | " << data.type << " | " << data.airline << " | Налёт: " << data.hours << " ч\n";
}

// Показывает операции в порядке добавления или сообщает, что история пуста.
void printHistory(const AircraftNode& node) {
    cout << "История обслуживания " << node.info.registration << ":\n";
    if (!node.firstOperation) {
        cout << "Записей об обслуживании пока нет.\n";
    }
    for (const MaintenanceNode* op = node.firstOperation; op; op = op->next) {
        const MaintenanceInfo& entry = op->info;
        cout << entry.date << " | " << entry.name << " | " << entry.type << " | " << entry.result << '\n';
    }
}

// Выводит суда, налёт которых строго больше введённого порога.
void printAboveHours(const AircraftList& fleet) {
    double threshold;
    if (!readNumber(cin, threshold, "Минимальный налёт в часах (неотрицательное число, дробная часть через точку, например 1000.5): ")) {
        return;
    }

    bool found = false;  // Станет true после вывода первого подходящего судна.
    for (const AircraftNode* node = fleet.head; node; node = node->next) {
        if (node->info.hours > threshold) {
            printAircraft(node->info);
            found = true;
        }
    }
    if (!found) cout << "Нет воздушных судов с налётом выше указанного.\n";
}

// Обновляет данные судна после проверки и возвращает true при изменении. Сохраняет историю ТО.
bool editAircraft(AircraftList& fleet, AircraftNode& node) {
    printAircraft(node.info);
    cout << "Введите регистрационный номер, тип, авиакомпанию и налёт.\n"
         << "Для отмены редактирования введите :q в любом поле.\n";

    AircraftInfo data;
    bool cancelled = false;  // При :q оставляем исходные данные и историю без изменений.
    if (!readAircraft(cin, data, true, &cancelled)) {
        if (cancelled) cout << "Редактирование отменено.\n";
        return false;
    }

    AircraftNode* existing = findAircraft(fleet, data.registration);
    if (existing && existing != &node) {
        cout << "Этот регистрационный номер уже используется.\n";
        return false;
    }
    if (data.registration == node.info.registration && data.type == node.info.type && data.airline == node.info.airline && data.hours == node.info.hours) {
        cout << "Данные совпадают с текущими.\n";
        return false;
    }

    // Обновляем обе ячейки только после успешной проверки всех полей.
    int oldIndex = getIndex(node.info.registration);
    node.info = data;
    fleet.byNumber[oldIndex] = nullptr;
    fleet.byNumber[getIndex(node.info.registration)] = &node;
    cout << "Данные обновлены.\n";
    return true;
}


//  Загрузка исходных данных и сохранение отчёта


const string REPORT_TITLE = "ВОЗДУШНЫЕ СУДА И ТЕХНИЧЕСКОЕ ОБСЛУЖИВАНИЕ";

// Для записи и чтения отчёта используем одинаковые подписи.
const string TOTAL_LABEL = "Всего судов — ";
const string REGISTRATION_LABEL = "Судно — ";
const string TYPE_LABEL = "Тип судна — ";
const string AIRLINE_LABEL = "Авиакомпания — ";
const string HOURS_LABEL = "Налёт (ч) — ";
const string COUNT_LABEL = "Операций ТО — ";
const string DATE_LABEL = "Дата выполнения — ";
const string SERVICE_LABEL = "Вид обслуживания — ";
const string RESULT_LABEL = "Результат — ";

// Нумерация операций начинается заново для каждого судна.
string operationLabel(long long number) {
    return "Операция " + to_string(number) + " — ";
}

// В отчёте пропускаем пустые строки и проверяем подписи полей.
bool readField(istream& file, const string& label, string& value) {
    do {
        if (!getline(file, value) || !validUtf8(value)) return false;
        trim(value);
    } while (value.empty());

    if (value.find(label) != 0) return false;
    value.erase(0, label.size());
    trim(value);
    return !value.empty();
}

// Итоги по полностью прочитанным карточкам судов.
struct ImportStats {
    long long total = 0;
    long long invalid = 0;
    long long duplicates = 0;
};

// Читаем поле до конца даже при ошибке значения. Потеря границы поля
// в отчёте или неожиданный конец файла прерывают весь импорт.
bool importField(istream& file, bool report, const string& label,
                 string& value, bool& valid) {
    do {
        if (!getline(file, value)) return false;
        trim(value);
    } while (report && value.empty());

    if (report) {
        if (value == label.substr(0, label.size() - 1)) value.clear();
        else if (value.find(label) == 0) value.erase(0, label.size());
        else return false;
        trim(value);
    }
    if (value.empty() || !validUtf8(value)) valid = false;
    return true;
}

// report получает true для отчёта с подписями и false для исходного файла.
bool readHeader(istream& file, bool& report, long long& aircraftCount) {
    string header;
    if (!readText(file, header)) return false;

    // Редактор может добавить метку BOM в начало любого из двух форматов.
    if (header.find("\xEF\xBB\xBF") == 0) header.erase(0, 3);
    report = header == REPORT_TITLE;
    if (report) {
        string count;
        if (!readField(file, TOTAL_LABEL, count)) return false;
        if (!parseNumber(count, aircraftCount)) return false;
    } else {
        if (header != "AIRCRAFT_V1" || !readNumber(file, aircraftCount)) return false;
    }
    return true;
}

// При неверных данных дочитываем всю историю, чтобы найти следующее судно.
bool loadAircraft(istream& file, AircraftList& loaded, bool report, ImportStats& stats) {
    AircraftInfo data;
    string hours, count;
    bool valid = true;  // Все поля судна и его операций должны быть корректны.
    if (!importField(file, report, REGISTRATION_LABEL, data.registration, valid) ||
        !importField(file, report, TYPE_LABEL, data.type, valid) ||
        !importField(file, report, AIRLINE_LABEL, data.airline, valid) ||
        !importField(file, report, HOURS_LABEL, hours, valid) ||
        !importField(file, report, COUNT_LABEL, count, valid)) return false;

    // Без количества операций граница следующего блока неизвестна.
    long long operations;
    if (!parseNumber(count, operations)) return false;
    if (getIndex(data.registration) < 0 || !parseNumber(hours, data.hours))
        valid = false;

    AircraftNode* node = valid ? addAircraft(loaded, data) : nullptr;
    for (long long j = 0; j < operations; ++j) {
        MaintenanceInfo op;
        if (!importField(file, report, operationLabel(j + 1), op.name, valid) ||
            !importField(file, report, DATE_LABEL, op.date, valid) ||
            !importField(file, report, SERVICE_LABEL, op.type, valid) ||
            !importField(file, report, RESULT_LABEL, op.result, valid)) return false;
        if (!isValidDate(op.date)) valid = false;
        if (valid && node) addMaintenance(node, op);
    }

    ++stats.total;
    if (!valid) {
        if (node) deleteAircraft(loaded, node);
        ++stats.invalid;
    } else if (!node) {
        ++stats.duplicates;
    }
    return true;
}

#ifdef _WIN32
// Передаём Windows путь в UTF-16, чтобы он мог содержать русские буквы.
wstring nativePath(const string& path) {
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(),
                                     path.size(), nullptr, 0);
    if (length == 0) return L"";
    wstring result(length, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path.data(),
                             path.size(), &result[0], length)) return L"";
    return result;
}
#else
// В Linux и macOS имя файла уже записано в UTF-8.
const string& nativePath(const string& path) {
    return path;
}
#endif

// Читаем оба формата. При ошибке вызывающая функция отбросит временный список.
bool loadFile(const string& path, AircraftList& loaded, ImportStats& stats) {
    ifstream file(nativePath(path).c_str(), ios::binary);
    bool report = false;  // true для отчёта, false для исходного формата AIRCRAFT_V1.
    long long aircraftCount;
    if (!readHeader(file, report, aircraftCount)) return false;


    for (long long i = 0; i < aircraftCount; ++i) {
        if (!loadAircraft(file, loaded, report, stats)) return false;
    }

    // За последней записью разрешены только пустые строки.
    string line;
    while (getline(file, line)) {
        trim(line);
        if (!line.empty()) return false;
    }
    return file.eof() && !file.bad();
}

// Считает записи для отчёта и для предупреждения перед удалением.
long long countOperations(const AircraftNode& node) {
    long long count = 0;
    for (const MaintenanceNode* op = node.firstOperation; op; op = op->next) {
        ++count;
    }
    return count;
}

// Для каждого судна выводим отдельный раздел с историей обслуживания.
void writeAircraft(ostream& file, const AircraftNode& node) {
    file << "\n" << REGISTRATION_LABEL << node.info.registration << '\n'
         << "  " << TYPE_LABEL << node.info.type << '\n'
         << "  " << AIRLINE_LABEL << node.info.airline << '\n'
         << "  " << HOURS_LABEL << node.info.hours << '\n'
         << "  " << COUNT_LABEL << countOperations(node) << '\n';

    long long number = 1;
    for (const MaintenanceNode* op = node.firstOperation; op; op = op->next) {
        file << "\n    " << operationLabel(number) << op->info.name << '\n'
             << "      " << DATE_LABEL << op->info.date << '\n'
             << "      " << SERVICE_LABEL << op->info.type << '\n'
             << "      " << RESULT_LABEL << op->info.result << '\n';
        ++number;
    }
}

// Вывод всех воздушных судов и истории обслуживания
// в консоль или текстовый файл
void printAll(ostream& output, const AircraftList& fleet) {
    long long aircraftCount = 0;

    // Подсчёт количества воздушных судов
    for (const AircraftNode* node = fleet.head;
         node; node = node->next) {
        ++aircraftCount;
    }

    // Вывод заголовка и количества судов
    output << REPORT_TITLE << '\n';
    output << TOTAL_LABEL << aircraftCount << '\n';

    // Последовательный вывод всех воздушных судов
    for (const AircraftNode* node = fleet.head;
         node; node = node->next) {
        writeAircraft(output, *node);
    }
}

// Сохранение информации в текстовый файл
bool saveFile(const string& path, const AircraftList& fleet) {
    ofstream file(nativePath(path).c_str());

    if (!file) return false;

    // Для повторной загрузки double без потери точности нужны до 17 значащих цифр.
    file.precision(17);

    // Вывод всех данных в файл
    printAll(file, fleet);

    file.close();

    return !file.fail();
}

// Устанавливает changed после полной загрузки или добавления новых судов.
void loadFromKeyboard(AircraftList& fleet, bool& changed) {
    bool append = false;  // true добавляет суда, false заменяет весь список.
    if (fleet.head) {
        int choice = getSubmenuChoice(
                    "\n=== Загрузка из файла ===\n",
                    "  1 - добавить данные из файла к текущим\n"
                    "  2 - заменить текущие данные данными из файла\n"
                    "  0 - отменить загрузку\n", 0, 2);

        if (choice <= 0) return;
        append = choice == 1;
        if (choice == 2 && !confirm(
                "Список будет заменён только корректными записями из файла. Продолжить (Y/N)? ")) {
            return;
        }
    }

    string path;
    if (!readText(cin, path, FILE_PATH_PROMPT)) return;

    AircraftList loaded;
    ImportStats stats;
    if (!loadFile(path, loaded, stats)) {
        cout << "Не удалось прочитать файл или нарушен формат данных. Загрузка отменена.\n"
             << "Полностью прочитано судов: " << stats.total
             << ". Принято: 0. Список не изменён.\n";
        return;
    }

    long long added = 0;
    if (!loaded.head) {
        cout << "В файле нет подходящих судов. Список не изменён.\n";
    } else if (append) {
        long long skipped;
        added = appendAircraft(fleet, loaded, skipped);
        stats.duplicates += skipped;
    } else {
        swapLists(fleet, loaded);
        added = stats.total - stats.invalid - stats.duplicates;
        cout << "Данные загружены.\n";
    }
    if (added > 0) changed = true;
    cout << "Считано судов: " << stats.total << "\n"
         << "Судов добавлено: " << added << "\n"
         << "Не принято: " << stats.total - added << "\n"
         << "Ошибки формата: " << stats.invalid << "\n"
         << "Пропущено из-за совпадения номера: " << stats.duplicates << ".\n";
}

// Получить дату и время для имени файла.
string currentDateTime() {
    time_t now = time(nullptr);
    if (now == -1) return "";

    tm* local = localtime(&now);
    if (local == nullptr) return "";

    char date[32];
    if (strftime(date, sizeof(date), "%Y-%m-%d_%H-%M-%S", local) == 0) {
        return "";
    }
    return date;
}

// Отделяем расширение от пути. Если расширения нет, используем .txt.
bool splitPath(const string& path, string& name, string& extension) {
    if (path.empty() || path.find('\0') != string::npos) return false;

    // Найти начало имени, чтобы пропустить точки в названиях папок.
    size_t start = 0;
    size_t slash = path.find_last_of("/\\");
    if (slash != string::npos) start = slash + 1;
    if (start == path.size()) return false;

    name = path;
    extension = ".txt";
    size_t dot = path.find_last_of('.');
    if (dot != string::npos && dot > start) {
        name = path.substr(0, dot);
        extension = path.substr(dot);
    }
    return true;
}

// Удаляет незавершённый отчёт, если запись или закрытие файла не удалось.
void removeReport(const string& path) {
#ifdef _WIN32
    DeleteFileW(nativePath(path).c_str());
#else
    remove(path.c_str());
#endif
}

// Занимаем свободное имя. CREATE_NEW и режим wx исключают перезапись при создании.
bool createReport(const string& base, const string& extension, string& fileName) {
    fileName = base + extension;
    unsigned int number = 2;
    while (true) {
#ifdef _WIN32
        HANDLE file = CreateFileW(nativePath(fileName).c_str(), GENERIC_WRITE, 0,
                                  nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            if (CloseHandle(file)) return true;
            removeReport(fileName);
            return false;
        }
        if (GetLastError() != ERROR_FILE_EXISTS) return false;
#else
        FILE* file = fopen(fileName.c_str(), "wx");
        if (file) {
            if (fclose(file) == 0) return true;
            removeReport(fileName);
            return false;
        }

        // Пробуем следующий номер только при наличии читаемого файла.
        if (!ifstream(fileName)) return false;
#endif
        fileName = base + "_" + to_string(number) + extension;
        ++number;
    }
}

// Возвращаем фактический путь только после успешной записи всего отчёта.
bool saveWithDate(const AircraftList& fleet, string& path) {
    string name, extension, fileName;
    if (!splitPath(path, name, extension)) return false;

    string date = currentDateTime();
    if (date.empty()) return false;
    if (!createReport(name + "_" + date, extension, fileName)) return false;

    if (!saveFile(fileName, fleet)) {
        removeReport(fileName);
        return false;
    }
    path = fileName;
    return true;
}

// Запрашивает имя файла и сообщает путь к готовому отчёту.
bool saveFromKeyboard(const AircraftList& fleet) {
    string path;
    if (!readText(cin, path, FILE_PATH_PROMPT)) return false;

    if (!saveWithDate(fleet, path)) {
        cout << "Не удалось сохранить данные.\n";
        return false;
    }

    cout << "Данные сохранены в файл: " << path << '\n';
    return true;
}

// Если changed установлен, разрешает выход после сохранения или подтверждения потери данных.
bool shouldExit(const AircraftList& fleet, bool changed) {
    if (!changed) return true;

    int choice = getSubmenuChoice(
        "\nЕсть несохранённые изменения. При выходе без сохранения они будут потеряны.\n",
        "  1 - сохранить данные и выйти\n"
        "  2 - выйти без сохранения\n", 1, 2);

    if (choice == 1) return saveFromKeyboard(fleet);
    return choice == 2 && confirm(
        "Подтвердите выход с потерей несохранённых изменений (Y/N): ");
}


//  Основной цикл программы и меню


const char ADD_PROMPT[] = "\nВведите :q в любом поле, чтобы отменить текущую запись и вернуться в главное меню.\n";

// Вводим суда до :q или конца ввода. Пропускаем повторные номера.
// Устанавливаем changed только после успешного добавления судна.
void addAircraftFromKeyboard(AircraftList& fleet, bool& changed) {
    cout << ADD_PROMPT;
    bool cancelled = false;  // Команда :q отменяет только незавершённую запись.
    AircraftInfo data;
    while (readAircraft(cin, data, true, &cancelled)) {
        if (addAircraft(fleet, data)) {
            changed = true;
            cout << "Воздушное судно добавлено.\n";
        } else {
            cout << "Этот регистрационный номер уже используется.\n";
        }
    }
}

// Для каждой новой операции запрашиваем номер судна. При :q возвращаемся в меню.
// Устанавливаем changed после добавления полной записи об обслуживании.
void addOperationsFromKeyboard(AircraftList& fleet, bool& changed) {
    cout << ADD_PROMPT;
    bool cancelled = false;  // Команда :q отменяет только незавершённую запись.
    while (cin && !cancelled) {
        AircraftNode* node = findAircraftFromKeyboard(fleet, &cancelled);
        if (!node) continue;

        MaintenanceInfo operation;
        if (!readOperation(cin, operation, true, &cancelled)) break;

        addMaintenance(node, operation);
        changed = true;
        cout << "Запись добавлена.\n";
    }
}

// Обрабатывает команды главного меню и следит за несохранёнными изменениями.
int runProgram() {
    clearScreen();
    const char* menuTitle =
    "\n=============== МЕНЮ ===============\n";

    const char* menuPrompt =
        "  1 - добавить воздушное судно\n"
        "  2 - удалить воздушное судно\n"
        "  3 - изменить данные воздушного судна\n"
        "  4 - добавить запись об обслуживании\n"
        "  5 - показать историю обслуживания\n"
        "  6 - найти судно по регистрационному номеру\n"
        "  7 - показать суда с налётом выше заданного\n"
        "  8 - загрузить данные из файла\n"
        "  9 - сохранить текстовый отчёт\n"
        "  10 - показать все суда и историю обслуживания\n"
        "  0 - выход\n"
        "====================================\n";
    AircraftList fleet;
    bool changed = false;  // После ввода или загрузки ещё не сохранён отчёт.
    bool finished = false;  // Выход разрешён. Конец ввода сам по себе этот флаг не меняет.
    cout.precision(10);

    while (cin && !finished) {
        int choice = getMenuChoice(menuTitle, menuPrompt, 10);
        if (choice < 0) break;

        switch (choice) {
        case 1:
            addAircraftFromKeyboard(fleet, changed);
            break;

        case 2: {
            AircraftNode* node = findAircraftFromKeyboard(fleet);
            if (!node) break;

            printAircraft(node->info);
            cout << "Записей ТО в истории: " << countOperations(*node) << '\n';
            if (!confirm("Удалить это судно и всю историю обслуживания (Y/N)? ")) {
                cout << "Удаление отменено.\n";
                break;
            }

            deleteAircraft(fleet, node);
            changed = true;
            cout << "Воздушное судно удалено.\n";
            break;
        }

        case 3: {
            AircraftNode* node = findAircraftFromKeyboard(fleet);
            if (node && editAircraft(fleet, *node)) changed = true;
            break;
        }

        case 4:
            addOperationsFromKeyboard(fleet, changed);
            break;

        case 5: {
            AircraftNode* node = findAircraftFromKeyboard(fleet);
            if (node) printHistory(*node);
            break;
        }

        case 6: {
            AircraftNode* node = findAircraftFromKeyboard(fleet);
            if (node) printAircraft(node->info);
            break;
        }

        case 7:
            printAboveHours(fleet);
            break;

        case 8:
            loadFromKeyboard(fleet, changed);
            break;

        case 9:
            if (saveFromKeyboard(fleet)) changed = false;
            break;

        case 10:
            // Вывод всех добавленных данных в консоль
            if (fleet.head) {
                printAll(cout, fleet);
            } else {
                cout << "Список воздушных судов пуст.\n";
            }
            break;

        case 0:
            finished = shouldExit(fleet, changed);
            break;
        }
    }

    if (!finished && changed) {
        cout << "\nВвод завершён. Изменения не были сохранены.\n";
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
