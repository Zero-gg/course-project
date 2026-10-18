#include "utils.h"
#include <iostream>
#include <conio.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <windows.h>

// Очистка текущей строки консоли (с возвратом курсора в начало строки)
static void clear_current_line() {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        CONSOLE_SCREEN_BUFFER_INFO csbi;
        if (GetConsoleScreenBufferInfo(hOut, &csbi)) {
            COORD coord = {0, csbi.dwCursorPosition.Y};
            DWORD written;
            FillConsoleOutputCharacterA(hOut, ' ', csbi.dwSize.X, coord, &written);
            FillConsoleOutputAttribute(hOut, csbi.wAttributes, csbi.dwSize.X, coord, &written);
            SetConsoleCursorPosition(hOut, coord);
            return;
        }
    }
#endif
    printf("\r\033[2K\r");
    fflush(stdout);
}

// Ввод целого числа в заданном диапазоне (однозначный ввод клавишей без Enter)
int safe_input_int(int min_val, int max_val, const char* prompt) {
    // Если диапазон выходит за рамки одной цифры, перенаправляем на многозначный ввод
    if (max_val > 9 || min_val < 0) {
        return safe_input_long_int(min_val, max_val, prompt);
    }

    if (prompt && prompt[0] != '\0') {
        printf("%s", prompt);
        fflush(stdout);
    }
    // Цикл для считывания нажатия клавиши
    while (true) {
        int ch = _getch();
        if (ch == 0 || (ch == 224 && _kbhit())) {
            _getch();
            continue;
        }
        if (ch == 3) continue; // Ctrl+C
        if (ch == EOF || ch == 26) return -1; // Ctrl+Z

        if (ch >= '0' + min_val && ch <= '0' + max_val) {
            printf("%c\n", ch);
            fflush(stdout);
            return ch - '0';
        } else {
            // Недопустимая клавиша - звуковой сигнал без изменения экрана
            printf("\a");
            fflush(stdout);
        }
    }
}

// Ввод многозначного целого числа с перезаписью строки ошибки на месте
int safe_input_long_int(int min_val, int max_val, const char* prompt) {
    bool has_error = false;
    char err_buf[32] = {0};

    while (true) {
        clear_current_line();
        if (!has_error) {
            if (prompt && prompt[0] != '\0') {
                printf("%s", prompt);
            }
        } else {
            printf("[Ошибка] Введено \"%s\" (допустимо: %d - %d). Повторите ввод: ",
                   err_buf, min_val, max_val);
        }
        fflush(stdout);

        char buf[32] = {0};
        int i = 0;

        while (true) {
            int ch = _getch();
            if (ch == 0 || (ch == 224 && _kbhit())) {
                _getch();
                continue;
            }
            if (ch == 3) continue; // Ctrl+C
            if (ch == EOF || ch == 26) return -1; // Ctrl+Z
            if (ch == '\r') { // Enter
                buf[i] = '\0';
                break;
            }
            if (ch == '\b') { // Backspace
                if (i > 0) {
                    i--;
                    printf("\b \b");
                    fflush(stdout);
                }
                continue;
            }
            bool allow_minus = (min_val < 0 && i == 0);
            if (((ch >= '0' && ch <= '9') || (allow_minus && ch == '-')) && i < 15) {
                buf[i++] = (char)ch;
                printf("%c", ch);
                fflush(stdout);
            }
        }

        if (i > 0) {
            char* endptr = nullptr;
            long val = strtol(buf, &endptr, 10);
            if (*endptr == '\0' && val >= min_val && val <= max_val) {
                clear_current_line();
                if (prompt && prompt[0] != '\0') {
                    printf("%s%ld\n", prompt, val);
                } else {
                    printf("%ld\n", val);
                }
                fflush(stdout);
                return (int)val;
            }
            strncpy(err_buf, buf, sizeof(err_buf) - 1);
            err_buf[sizeof(err_buf) - 1] = '\0';
        } else {
            strncpy(err_buf, "<пусто>", sizeof(err_buf) - 1);
        }

        has_error = true;
        printf("\a");
        fflush(stdout);
    }
}

// Функция ожидания нажатия 'Enter' перед возвратом в меню
void Pause_And_Return() {
    printf("\nНажмите Enter для продолжения...\n");
    fflush(stdout);
    while (true) {
        int c = _getch();
        if (c == 0 || (c == 224 && _kbhit())) {
            _getch();
            continue;
        }
        if (c == '\r') {
            break;
        } else if (c == 3) {
            continue;
        }
    }
}

// Ввод строки символов с клавиатуры
bool safe_input_string(char* buffer, int max_len, bool allow_spaces) {
    int i = 0; // счетчик фактически введенных символов
    while (true) {
        int ch = _getch();
        if (ch == 0 || (ch == 224 && _kbhit())) {
            _getch();
            continue;
        }
        if (ch == 3 || ch == EOF || ch == 26) {
            continue;
        }
        if (ch == '\r') { // Enter
            buffer[i] = '\0';
            printf("\n");
            fflush(stdout);
            return true;
        }
        if (ch == '\b') { // Backspace
            if (i > 0) {
                i--;
                printf("\b \b");
                fflush(stdout);
            }
            continue;
        }
        if (!allow_spaces && ch == ' ') continue;

        if (ch == ' ' && i < max_len - 1) {
            buffer[i++] = (char)ch;
            printf(" ");
            fflush(stdout);
            continue;
        }

        if (i < max_len - 1 && ch >= 32 && ch <= 255) {
            buffer[i++] = (char)ch;
            printf("%c", ch);
            fflush(stdout);
        }
    }
}