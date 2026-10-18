#ifndef UTILS_H
#define UTILS_H

// ============================================================================
// Вспомогательные функции для ввода с клавиатуры и взаимодействия с консолью
// ============================================================================

// Ввод целого числа в заданном диапазоне (для пунктов меню)
int safe_input_int(int min_val, int max_val, const char* prompt = "");

// Ввод многозначного целого числа в заданном диапазоне (для порогов и параметров)
int safe_input_long_int(int min_val, int max_val, const char* prompt = "");

// Ввод строки символов с клавиатуры
bool safe_input_string(char* buffer, int max_len, bool allow_spaces = true);

// Функция ожидания нажатия клавиши 'Enter' перед возвратом в меню
void Pause_And_Return();

#endif // UTILS_H