#include "utils.h"
#include <iostream>
#include <string>
#include <conio.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>

// Ввод целого числа в заданном диапазоне (однозначный ввод клавишей без Enter)
int safe_input_int(int min_val, int max_val, const char* prompt) {
    // Защита от некорректно заданных границ диапазона
    if (min_val > max_val) {
        return -1;
    }

    // Если диапазон выходит за рамки одной цифры (0..9), перенаправляем на многозначный ввод
    if (max_val > 9 || min_val < 0) {
        return safe_input_long_int(min_val, max_val, prompt);
    }

    // Вывод текста приглашения, если он передан
    if (prompt && prompt[0] != '\0') {
        printf("%s", prompt);
        fflush(stdout);
    }

    // Цикл для считывания нажатия клавиши с клавиатуры
    while (true) {
        // Захват нажатия клавиши без автоматического эха в консоль
        int ch = _getch();

        // Фильтрация управляющих клавиш (стрелки, функциональные клавиши F1-F12 и т.д.)
        if (ch == 0 || (ch == 224 && _kbhit())) {
            _getch(); // Считываем второй скан-код расширенной клавиши
            continue;
        }
        // Защита от аварийного прерывания работы программы
        if (ch == 3) continue; // Ctrl+C - игнорируем
        if (ch == EOF || ch == 26) return -1; // Ctrl+Z / EOF - сигнал отмены ввода

        // Проверка, является ли нажатая клавиша допустимой цифрой в диапазоне [min_val, max_val]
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

// Ввод многозначного целого числа с проверкой диапазона и защитой от переполнения
int safe_input_long_int(int min_val, int max_val, const char* prompt) {
    // Защита от некорректно заданных границ диапазона
    if (min_val > max_val) {
        return -1;
    }

    bool has_error = false;  // Флаг наличия ошибки на предыдущей попытке ввода
    char err_buf[32] = {0};  // Буфер для сохранения ошибочной строки и вывода ее пользователю

    // Внешний цикл повторных попыток ввода до получения корректного числа
    while (true) {
        // Отображение приглашения к вводу или сообщения об ошибке предыдущей попытки
        if (!has_error) {
            if (prompt && prompt[0] != '\0') {
                printf("%s", prompt);
            }
        } else {
            printf("[Ошибка] Введено \"%s\" (допустимо: %d - %d). Повторите ввод: ",
                   err_buf, min_val, max_val);
        }
        fflush(stdout);

        char buf[32] = {0}; // Буфер для накопления вводимых символов числа
        int i = 0;          // Текущее количество введенных символов

        // Внутренний цикл посимвольного считывания строки числа
        while (true) {
            // Захват нажатия клавиши
            int ch = _getch();

            // Фильтрация управляющих клавиш (стрелки, функциональные клавиши и т.д.)
            if (ch == 0 || (ch == 224 && _kbhit())) {
                _getch();
                continue;
            }
            // Защита от прерывания программы
            if (ch == 3) continue; // Ctrl+C - игнорируем
            if (ch == EOF || ch == 26) {
                printf("\n");
                fflush(stdout);
                return -1; // Ctrl+Z / EOF - отмена операции
            }
            // Подтверждение ввода по клавише Enter
            if (ch == '\r' || ch == '\n') { // Enter
                buf[i] = '\0';
                printf("\n");
                fflush(stdout);
                break;
            }
            // Обработка удаления последнего введенного символа
            if (ch == '\b') { // Backspace
                if (i > 0) {
                    i--;
                    // \b — сдвиг курсора влево, ' ' — затирание символа пробелом, \b — повторный сдвиг влево
                    printf("\b \b");
                    fflush(stdout);
                }
                continue;
            }
            // Знак минуса разрешен только на первой позиции и только если min_val < 0
            bool allow_minus = (min_val < 0 && i == 0);
            // Принимаем только цифры и (при необходимости) ведущий минус, ограничивая длину буфера (до 15 символов)
            if (((ch >= '0' && ch <= '9') || (allow_minus && ch == '-')) && i < 15) {
                buf[i++] = (char)ch;
                printf("%c", ch);
                fflush(stdout);
            }
        }

        // Проверка и преобразование накопленной строки в целое число
        if (i > 0) {
            char* endptr = nullptr;
            errno = 0;
            // Используем strtoll для надежного парсинга и отслеживания переполнения через errno
            long long val = strtoll(buf, &endptr, 10);
            // Убеждаемся, что нет переполнения, разобрана вся строка и число попадает в [min_val, max_val]
            if (errno == 0 && endptr != buf && *endptr == '\0' && val >= min_val && val <= max_val) {
                return (int)val;
            }
            // Сохранение некорректного ввода для вывода в сообщении об ошибке
            strncpy(err_buf, buf, sizeof(err_buf) - 1);
            err_buf[sizeof(err_buf) - 1] = '\0';
        } else {
            // Обработка пустого ввода (пользователь сразу нажал Enter)
            strncpy(err_buf, "<пусто>", sizeof(err_buf) - 1);
            err_buf[sizeof(err_buf) - 1] = '\0';
        }

        // Фиксация ошибки и звуковой сигнал перед следующей попыткой ввода
        has_error = true;
        printf("\a");
        fflush(stdout);
    }
}

// Функция ожидания нажатия 'Enter' перед возвратом в меню
void Pause_And_Return() {
    printf("\nНажмите Enter для продолжения...\n");
    fflush(stdout);
    // Цикл ожидания нажатия клавиши
    while (true) {
        // Захват нажатия клавиши
        int c = _getch();
        // Фильтрация управляющих клавиш (стрелки, функциональные клавиши и т.д.)
        if (c == 0 || (c == 224 && _kbhit())) {
            _getch();
            continue;
        }
        // Завершаем паузу при нажатии Enter либо при получении EOF/Ctrl+Z
        if (c == '\r' || c == '\n' || c == EOF || c == 26) {
            break;
        } else if (c == 3) {
            // Защита от прерывания программы (Ctrl+C - игнорируем)
            continue;
        }
        // Любые другие клавиши игнорируются и не печатаются в терминал
    }
}

// Ввод строки символов с клавиатуры через стандартный поток std::cin
// (корректно поддерживает вставку текста и букву 'а' с кодом 224 в CP1251)
bool safe_input_string(char* buffer, int max_len, bool allow_spaces) {
    // Проверка корректности переданного буфера и его размера
    if (buffer == nullptr || max_len <= 0) {
        return false;
    }

    // Принудительный сброс буфера вывода перед ожиданием ввода от пользователя
    fflush(stdout);
    std::string line;
    // Считывание всей строки целиком; при EOF или сбое потока восстанавливаем состояние ввода
    if (!std::getline(std::cin, line)) {
        std::cin.clear();
        clearerr(stdin);
        buffer[0] = '\0';
        return false;
    }

    // Удаление завершающего символа возврата каретки '\r' (при перенаправлении CRLF-ввода)
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }

    int out_idx = 0; // Индекс записи очищенных символов в выходной буфер
    // Посимвольная фильтрация и перенос строки в целевой буфер
    for (unsigned char ch : line) {
        // Оставляем место под завершающий нулевой байт '\0'
        if (out_idx >= max_len - 1) {
            break;
        }
        // Пропуск пробелов и табуляции, если ввод пробелов запрещен
        if (!allow_spaces && (ch == ' ' || ch == '\t')) {
            continue;
        }
        // Отбрасывание непечатаемых управляющих ASCII-символов (0..31 и DEL=127)
        if (ch < 32 || ch == 127) {
            continue;
        }
        buffer[out_idx++] = (char)ch;
    }
    buffer[out_idx] = '\0';
    return true;
}
