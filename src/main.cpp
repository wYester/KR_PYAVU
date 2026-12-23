#include "aircraft.h"

#include <clocale>

int main() {
    #ifdef _WIN32
        // В Windows настраиваем кодировку для корректного отображения русского текста
        system("chcp 1251 > nul");
    #endif
    return runProgram();
}
