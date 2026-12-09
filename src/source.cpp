//
// Курсовой проект: "Разработка консольного приложения на C++ для формирования
// и анализа частотного словаря текста на основе бинарного дерева поиска"
//

#include "source.h"
#include "utils.h"
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <conio.h>
#include <cmath>
#include <ctime>
#include <algorithm>
#include <cstring>

// ============================================================================
// Глобальные переменные состояния приложения
// ============================================================================
static std::string g_loaded_filename = "";
static bool g_is_modified = false;
static int g_total_words_loaded = 0;

// ============================================================================
// Вспомогательные функции обработки текста и нормализации
// ============================================================================

// Проверка, является ли символ буквой (русской в CP1251 или латинской)
bool Is_Letter(unsigned char c) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return true;
    if (c >= 0xC0 || c == 0xA8 || c == 0xB8) return true;
    return false;
}

// Приведение символа к нижнему регистру (с поддержкой кириллицы CP1251)
char To_Lower_Char(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return (char)(c + 0x20);
    if (c >= 0xC0 && c <= 0xDF) return (char)(c + 0x20);
    if (c == 0xA8) return (char)0xB8;
    return (char)c;
}

// Получение ранга символа для алфавитной сортировки (латиница + кириллица с буквой Ё)
int Get_Char_Rank(unsigned char c) {
    if (c == '-') return 1;
    if (c >= 'a' && c <= 'z') return c - 0x57;
    if (c >= 0xE0 && c <= 0xE5) return c - 0x7c;
    if (c == 0xB8) return 0x6A;
    if (c > 0xE5) return c - 0x7b;
    return c + 0x12c;
}

// Лексикографическое сравнение двух слов с учетом алфавитного порядка
int Compare_Words(const std::string& a, const std::string& b) {
    size_t min_len = (a.length() < b.length()) ? a.length() : b.length();
    for (size_t i = 0; i < min_len; ++i) {
        int rank_a = Get_Char_Rank((unsigned char)a[i]);
        int rank_b = Get_Char_Rank((unsigned char)b[i]);
        if (rank_a != rank_b) {
            return rank_a - rank_b;
        }
    }
    if (a.length() < b.length()) return -1;
    if (a.length() > b.length()) return 1;
    return 0;
}

// ============================================================================
// Алгоритмические функции бинарного дерева поиска
// ============================================================================

// Вставка слова в бинарное дерево поиска
void Insert_Word(TreeNode*& root, const std::string& word) {
    if (root == nullptr) {
        root = new TreeNode();
        root->word = word;
        root->count = 1;
        root->left = nullptr;
        root->right = nullptr;
        return;
    }
    int cmp = Compare_Words(word, root->word);
    if (cmp == 0) {
        root->count++;
    } else if (cmp < 0) {
        Insert_Word(root->left, word);
    } else {
        Insert_Word(root->right, word);
    }
}

// Поиск узла по ключевому слову в бинарном дереве поиска
TreeNode* Search_Word(TreeNode* root, const std::string& word) {
    if (root == nullptr) return nullptr;
    int cmp = Compare_Words(word, root->word);
    if (cmp == 0) return root;
    if (cmp < 0) return Search_Word(root->left, word);
    return Search_Word(root->right, word);
}

// Полное освобождение динамической памяти, занятой деревом
void Clear_Tree(TreeNode*& root) {
    if (root == nullptr) return;
    Clear_Tree(root->left);
    Clear_Tree(root->right);
    delete root;
    root = nullptr;
}

// Вычисление высоты бинарного дерева поиска
int Get_Tree_Height(TreeNode* root) {
    if (root == nullptr) return 0;
    int l = Get_Tree_Height(root->left);
    int r = Get_Tree_Height(root->right);
    return 1 + (l > r ? l : r);
}

// Подсчет общего количества уникальных узлов (слов) в дереве
int Get_Unique_Words_Count(TreeNode* root) {
    if (root == nullptr) return 0;
    return 1 + Get_Unique_Words_Count(root->left) + Get_Unique_Words_Count(root->right);
}

// Подсчет суммарного количества всех словоупотреблений в дереве
int Get_Total_Words_Count(TreeNode* root) {
    if (root == nullptr) return 0;
    return root->count + Get_Total_Words_Count(root->left) + Get_Total_Words_Count(root->right);
}

// Токенизация и парсинг текста с заполнением бинарного дерева
void Parse_Text_To_Tree(const std::string& text, TreeNode*& root, int& total_words, int& unique_words) {
    total_words = 0;
    std::string current_word = "";
    size_t len = text.length();

    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (Is_Letter(c)) {
            current_word += To_Lower_Char(c);
        } else if (c == '-') {
            if (!current_word.empty() && (i + 1 < len) && Is_Letter((unsigned char)text[i + 1])) {
                current_word += '-';
            } else {
                if (!current_word.empty()) {
                    Insert_Word(root, current_word);
                    total_words++;
                    current_word.clear();
                }
            }
        } else {
            if (!current_word.empty()) {
                Insert_Word(root, current_word);
                total_words++;
                current_word.clear();
            }
        }
    }

    if (!current_word.empty()) {
        Insert_Word(root, current_word);
        total_words++;
        current_word.clear();
    }

    unique_words = Get_Unique_Words_Count(root);
    g_total_words_loaded = total_words;
}

// ============================================
// Функции обхода дерева и обработки данных
// ============================================

// Рекурсивный симметричный обход с постраничным табличным выводом
static bool Print_Table_Recursive(TreeNode* root, int& counter, int total_words, int& lines_on_page) {
    if (root == nullptr) return true;

    // 1. Обход левого поддерева
    if (!Print_Table_Recursive(root->left, counter, total_words, lines_on_page)) {
        return false;
    }

    // 2. Обработка текущего узла
    counter++;
    double pct = (total_words > 0) ? (100.0 * root->count / total_words) : 0.0;
    printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, root->word.c_str(), root->count, pct);
    lines_on_page++;

    // Постраничный вывод по 25 записей на экран
    if (lines_on_page >= 25) {
        printf("+-------+----------------------------------+--------------+-----------+\n");
        printf("Нажмите любую клавишу для продолжения (или '0' для возврата в меню)... ");
        int key = _getch();
        if (key == '0') {
            printf("\nВывод прерван пользователем.\n");
            return false;
        }
        printf("\n\n+-------+----------------------------------+--------------+-----------+\n");
        printf("|   №   | Слово                            | Частота      | Доля      |\n");
        printf("+-------+----------------------------------+--------------+-----------+\n");
        lines_on_page = 0;
    }

    // 3. Обход правого поддерева
    return Print_Table_Recursive(root->right, counter, total_words, lines_on_page);
}

// Отображение всех слов словаря в алфавитном порядке
void Show_Alphabetical_Dictionary(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    int unique_cnt = Get_Unique_Words_Count(root);
    int total_cnt = Get_Total_Words_Count(root);

    printf("=== ЧАСТОТНЫЙ СЛОВАРЬ (В АЛФАВИТНОМ ПОРЯДКЕ) ===\n");
    printf("Уникальных слов (узлов): %d | Всего словоупотреблений: %d\n\n", unique_cnt, total_cnt);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("|   №   | Слово                            | Частота      | Доля      |\n");
    printf("+-------+----------------------------------+--------------+-----------+\n");

    int counter = 0;
    int lines_on_page = 0;
    Print_Table_Recursive(root, counter, total_cnt, lines_on_page);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("Отображено записей: %d из %d.\n", counter, unique_cnt);
}

// Однопроходный обход для поиска максимальной частоты в дереве
static void Find_Max_Frequency_Recursive(TreeNode* root, int& max_count) {
    if (root == nullptr) return;
    Find_Max_Frequency_Recursive(root->left, max_count);
    if (root->count > max_count) {
        max_count = root->count;
    }
    Find_Max_Frequency_Recursive(root->right, max_count);
}

// Однопроходный обход для вывода слов, имеющих максимальную частоту
static void Print_Max_Words_Recursive(TreeNode* root, int max_count, int& counter, int total_words) {
    if (root == nullptr) return;
    Print_Max_Words_Recursive(root->left, max_count, counter, total_words);
    if (root->count == max_count) {
        counter++;
        double pct = (total_words > 0) ? (100.0 * root->count / total_words) : 0.0;
        printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, root->word.c_str(), root->count, pct);
    }
    Print_Max_Words_Recursive(root->right, max_count, counter, total_words);
}

// Определение и вывод наиболее часто встречающегося слова (слов)
void Show_Most_Frequent_Word(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    int max_count = 0;
    Find_Max_Frequency_Recursive(root, max_count);

    if (max_count == 0) {
        printf("В словаре нет записей.\n");
        return;
    }

    int total_cnt = Get_Total_Words_Count(root);
    printf("=== НАИБОЛЕЕ ЧАСТО ВСТРЕЧАЮЩИЕСЯ СЛОВА ===\n");
    printf("Максимальная зафиксированная частота: %d раз(а)\n\n", max_count);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("|   №   | Слово                            | Частота      | Доля      |\n");
    printf("+-------+----------------------------------+--------------+-----------+\n");

    int counter = 0;
    Print_Max_Words_Recursive(root, max_count, counter, total_cnt);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("Всего самых частых слов: %d.\n", counter);
}

// Рекурсивный обход для фильтрации слов по заданному порогу частоты K
static bool Filter_Threshold_Recursive(TreeNode* root, int threshold, int& counter, int total_words, int& lines_on_page) {
    if (root == nullptr) return true;

    if (!Filter_Threshold_Recursive(root->left, threshold, counter, total_words, lines_on_page)) {
        return false;
    }

    // Проверка выполнения условия фильтрации: частота >= K
    if (root->count >= threshold) {
        counter++;
        double pct = (total_words > 0) ? (100.0 * root->count / total_words) : 0.0;
        printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, root->word.c_str(), root->count, pct);
        lines_on_page++;

        if (lines_on_page >= 25) {
            printf("+-------+----------------------------------+--------------+-----------+\n");
            printf("Нажмите любую клавишу для продолжения (или '0' для возврата в меню)... ");
            int key = _getch();
            if (key == '0') {
                printf("\nВывод прерван пользователем.\n");
                return false;
            }
            printf("\n\n+-------+----------------------------------+--------------+-----------+\n");
            printf("|   №   | Слово                            | Частота      | Доля      |\n");
            printf("+-------+----------------------------------+--------------+-----------+\n");
            lines_on_page = 0;
        }
    }

    return Filter_Threshold_Recursive(root->right, threshold, counter, total_words, lines_on_page);
}

// Отображение слов, встречающихся не менее заданного числа раз (порог K)
void Filter_Words_By_Threshold(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    int total_cnt = Get_Total_Words_Count(root);
    int max_freq = 0;
    Find_Max_Frequency_Recursive(root, max_freq);

    printf("=== ФИЛЬТРАЦИЯ СЛОВ ПО ПОРОГУ ЧАСТОТЫ (COUNT >= K) ===\n");
    printf("Общее число словоупотреблений: %d | Максимальная частота в словаре: %d\n\n", total_cnt, max_freq);

    int threshold = safe_input_long_int(0, max_freq, "Введите минимальный порог частоты K (0 - отмена): ");
    if (threshold <= 0) {
        printf("Операция отменена.\n");
        return;
    }

    printf("\nСлова с частотой появления не менее %d раз(а):\n", threshold);
    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("|   №   | Слово                            | Частота      | Доля      |\n");
    printf("+-------+----------------------------------+--------------+-----------+\n");

    int counter = 0;
    int lines_on_page = 0;
    Filter_Threshold_Recursive(root, threshold, counter, total_cnt, lines_on_page);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    if (counter == 0) {
        printf("Слов с частотой >= %d не обнаружено.\n", threshold);
    } else {
        printf("Всего найдено слов, удовлетворяющих условию: %d.\n", counter);
    }
}

// ============================================================================
// Вспомогательная функция сбора слов словаря в алфавитном порядке
// ============================================================================
static void Collect_Words_Recursive(TreeNode* root, std::vector<std::string>& words) {
    if (root == nullptr) return;
    Collect_Words_Recursive(root->left, words);
    words.push_back(root->word);
    Collect_Words_Recursive(root->right, words);
}

// Интерактивный поиск заданного слова в дереве и отображение его частоты
void Search_Word_Interactive(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    std::vector<std::string> words;
    Collect_Words_Recursive(root, words);

    printf("=== ПОИСК СЛОВА В ЧАСТОТНОМ СЛОВАРЕ ===\n");
    printf("Слова, содержащиеся в словаре (всего уникальных: %zu):\n\n", words.size());

    // Вывод списка слов компактной таблицей в 3 колонки
    const size_t max_display = 45;
    size_t display_count = (words.size() > max_display) ? max_display : words.size();

    for (size_t i = 0; i < display_count; ++i) {
        printf(" [%2zu] %-20.20s ", i + 1, words[i].c_str());
        if ((i + 1) % 3 == 0 || i + 1 == display_count) {
            printf("\n");
        }
    }
    if (words.size() > max_display) {
        printf(" ... и еще %zu слов (полный алфавитный список доступен в пункте 3 меню)\n", words.size() - max_display);
    }
    printf("-------------------------------------------------------------------------------\n");
    printf("Подсказка: вы можете ввести искомое слово или его номер из списка выше.\n");

    while (true) {
        printf("\nВведите слово или номер из списка (Enter - возврат в меню): ");

        char buf[256];
        if (!safe_input_string(buf, sizeof(buf), false) || strlen(buf) == 0) {
            printf("Поиск завершен.\n");
            break;
        }

        std::string input_str(buf);
        bool is_number = true;
        for (char c : input_str) {
            if (!isdigit((unsigned char)c)) {
                is_number = false;
                break;
            }
        }

        std::string search_str = "";
        if (is_number && !input_str.empty()) {
            try {
                int idx = std::stoi(input_str);
                if (idx >= 1 && idx <= (int)words.size()) {
                    search_str = words[idx - 1];
                    printf("Выбран номер [%d] -> \"%s\"\n", idx, search_str.c_str());
                } else {
                    printf("[-] Номер %d вне диапазона (1 - %zu).\n", idx, words.size());
                    continue;
                }
            } catch (...) {
                is_number = false;
            }
        }

        if (!is_number) {
            // Приведение символов к нижнему регистру
            for (char c : input_str) {
                search_str += To_Lower_Char((unsigned char)c);
            }
        }

        TreeNode* found = Search_Word(root, search_str);
        if (found != nullptr) {
            int total_cnt = Get_Total_Words_Count(root);
            double pct = (total_cnt > 0) ? (100.0 * found->count / total_cnt) : 0.0;
            printf("\n[+] Слово \"%s\" НАЙДЕНО в словаре:\n", found->word.c_str());
            printf("    - Частота встречаемости: %d раз(а)\n", found->count);
            printf("    - Относительная частота: %.4f%% от всех словоупотреблений\n", pct);
        } else {
            printf("\n[-] Слово \"%s\" НЕ НАЙДЕНО в частотном словаре.\n", search_str.c_str());
        }
    }
}

// Псевдографический вывод поддерева в стиле Ron Greenberg (горизонтальная ветвящаяся структура)
static void Print_Tree_Greenberg_Recursive(const std::string& padding, const std::string& edge, TreeNode* node, bool has_left_sibling) {
    if (node == nullptr) return;

    printf("%s%s\"%s\" (частота: %d)\n",
           padding.c_str(),
           edge.c_str(),
           node->word.c_str(),
           node->count);

    if (node->left == nullptr && node->right == nullptr) {
        // Если у листа есть левый брат уровнем ниже, продлеваем вертикальную черту связи
        if (has_left_sibling) {
            printf("%s|\n", padding.c_str());
        }
    } else {
        std::string new_padding = padding + (has_left_sibling ? "|    " : "     ");
        Print_Tree_Greenberg_Recursive(new_padding, "|----[R] ", node->right, node->left != nullptr);
        Print_Tree_Greenberg_Recursive(new_padding, "|____[L] ", node->left, false);
    }
}

// Псевдографическая визуализация структуры бинарного дерева поиска
void Show_Tree_Structure(TreeNode* root) {
    if (root == nullptr) {
        printf("Дерево пусто. Нечего отображать.\n");
        return;
    }

    int node_count = Get_Unique_Words_Count(root);
    int tree_height = Get_Tree_Height(root);

    printf("===============================================================================\n");
    printf("         ВИЗУАЛИЗАЦИЯ СТРУКТУРЫ БИНАРНОГО ДЕРЕВА ПОИСКА (БДП)                  \n");
    printf("===============================================================================\n");
    printf("  Корень дерева:           \"%s\" (частота: %d)\n", root->word.c_str(), root->count);
    printf("  Всего узлов (слов):      %d\n", node_count);
    printf("  Высота дерева:           %d уровней\n", tree_height);
    printf("-------------------------------------------------------------------------------\n");
    printf("  Легенда:\n");
    printf("    [КОРЕНЬ]  - корневой узел дерева (начало ветвления слева)\n");
    printf("    |----[R]  - правый потомок (слово лексикографически БОЛЬШЕ родителя)\n");
    printf("    |____[L]  - левый потомок (слово лексикографически МЕНЬШЕ родителя)\n");
    printf("    |         - вертикальная связь между потомками одного узла\n");
    printf("-------------------------------------------------------------------------------\n\n");

    printf("[КОРЕНЬ] \"%s\" (частота: %d)\n", root->word.c_str(), root->count);
    Print_Tree_Greenberg_Recursive("", "|----[R] ", root->right, root->left != nullptr);
    Print_Tree_Greenberg_Recursive("", "|____[L] ", root->left, false);
}

// Однопроходный поиск минимальной частоты в дереве
static void Find_Min_Frequency_Recursive(TreeNode* root, int& min_count) {
    if (root == nullptr) return;
    Find_Min_Frequency_Recursive(root->left, min_count);
    if (root->count < min_count) {
        min_count = root->count;
    }
    Find_Min_Frequency_Recursive(root->right, min_count);
}

// Отображение сводной статистики по словарю и дереву поиска
void Show_Dictionary_Statistics(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    int unique_words = Get_Unique_Words_Count(root);
    int total_words = Get_Total_Words_Count(root);
    int height = Get_Tree_Height(root);

    int max_freq = 0;
    Find_Max_Frequency_Recursive(root, max_freq);

    int min_freq = (root != nullptr) ? root->count : 0;
    Find_Min_Frequency_Recursive(root, min_freq);

    // Теоретическая минимальная высота идеально сбалансированного бинарного дерева: ceil(log2(N + 1))
    int min_possible_height = (int)std::ceil(std::log2(unique_words + 1));
    double balance_factor = (min_possible_height > 0) ? ((double)height / min_possible_height) : 1.0;

    printf("=== СВОДНАЯ СТАТИСТИКА ЧАСТОТНОГО СЛОВАРЯ И СТРУКТУРЫ ДЕРЕВА ===\n");
    if (!g_loaded_filename.empty()) {
        printf("Исходный файл источника данных:          %s\n", g_loaded_filename.c_str());
    }
    printf("Общее количество обработанных слов:      %d\n", total_words);
    printf("Количество уникальных слов (узлов БДП):  %d\n", unique_words);
    printf("Коэффициент лексического разнообразия:   %.2f%%\n", (total_words > 0 ? (100.0 * unique_words / total_words) : 0.0));
    printf("Максимальная частота слова:              %d\n", max_freq);
    printf("Минимальная частота слова:               %d\n", min_freq);
    printf("Средняя частота на уникальное слово:     %.2f\n", (unique_words > 0 ? (double)total_words / unique_words : 0.0));
    printf("Фактическая высота бинарного дерева:     %d уровней\n", height);
    printf("Теоретическая высота (для АВЛ/идеала):   %d уровней\n", min_possible_height);
    printf("Коэффициент вытянутости дерева:          %.2f (1.0 = идеально сбалансировано)\n", balance_factor);
}

// ============================================================================
// Функции загрузки данных (из файлов и с клавиатуры)
// ============================================================================

// Загрузка текстовых данных из файла
void Load_Data_File(TreeNode*& root) {
    if (root != nullptr) {
        printf("Внимание! Загрузка новых данных удалит текущую структуру словаря.\n");
        if (safe_input_int(0, 1, "Вы действительно хотите продолжить? (1 - Да, 0 - Нет): ") == 0) {
            return;
        }
        printf("\n");
    }

    printf("Поиск доступных текстовых файлов (*.txt)...\n");

    // Сканирование директорий: текущая папка, data/ и tests/
    std::vector<std::string> search_dirs = { ".", "data", "tests", "../data", "../tests" };
    std::vector<std::string> txt_files;

    for (const auto& dir : search_dirs) {
        if (std::filesystem::exists(dir) && std::filesystem::is_directory(dir)) {
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                if (entry.is_regular_file() && entry.path().extension() == ".txt") {
                    std::string fpath = entry.path().lexically_normal().string();
                    std::string fname = entry.path().filename().string();
                    // Пропуск выходных сохраненных словарей
                    if (fname.starts_with("frequency_dict") || fname.starts_with("dictionary")) {
                        continue;
                    }
                    // Исключение дубликатов
                    if (std::find(txt_files.begin(), txt_files.end(), fpath) == txt_files.end()) {
                        txt_files.push_back(fpath);
                    }
                }
            }
        }
    }

    if (txt_files.empty()) {
        printf("[-] В доступных каталогах не найдено текстовых файлов (*.txt).\n");
        printf("    Поместите текстовый файл в папку data/ или tests/.\n");
        return;
    }

    printf("\nДоступные файлы для загрузки:\n");
    for (size_t i = 0; i < txt_files.size(); ++i) {
        printf("\t%zu. %s\n", i + 1, txt_files[i].c_str());
    }
    printf("\t0. Отмена\n");

    printf("\n");
    int choice = safe_input_int(0, (int)txt_files.size(), "Выберите номер файла: ");
    if (choice == 0 || choice == -1) {
        printf("Загрузка отменена.\n");
        return;
    }

    std::string target_path = txt_files[choice - 1];

    std::ifstream in_file(target_path, std::ios::binary);
    if (!in_file.is_open()) {
        printf("Ошибка открытия файла \"%s\"!\n", target_path.c_str());
        return;
    }

    std::stringstream buffer;
    buffer << in_file.rdbuf();
    std::string text_content = buffer.str();
    in_file.close();

    if (text_content.empty()) {
        printf("Выбранный файл \"%s\" пуст!\n", target_path.c_str());
        return;
    }

    // Очистка предыдущего дерева перед загрузкой новых данных
    Clear_Tree(root);

    int total_words = 0;
    int unique_words = 0;
    Parse_Text_To_Tree(text_content, root, total_words, unique_words);

    g_loaded_filename = target_path;
    g_is_modified = false;

    printf("\n[OK] Текст успешно загружен из файла \"%s\"!\n", target_path.c_str());
    printf("     Прочитано слов: %d\n", total_words);
    printf("     Сформировано узлов БДП (уникальных слов): %d\n", unique_words);
    printf("     Высота сформированного дерева: %d\n", Get_Tree_Height(root));
}

// Загрузка текстовых данных из консоли (ручной ввод)
void Load_Data_Keyboard(TreeNode*& root) {
    if (root != nullptr) {
        printf("Внимание! Ввод новых данных удалит текущую структуру словаря.\n");
        if (safe_input_int(0, 1, "Вы действительно хотите продолжить? (1 - Да, 0 - Нет): ") == 0) {
            return;
        }
        printf("\n");
    }

    printf("Введите строку текста для частотного анализа:\n");
    printf("(Например: Программа формирует частотный словарь. Анализ словаря выполняется по дереву.)\n");
    printf("Ввод (Enter на пустой строке - отмена): ");

    char buffer[4096];
    if (!safe_input_string(buffer, sizeof(buffer), true) || strlen(buffer) == 0) {
        printf("Ввод отменен пользователем.\n");
        return;
    }

    Clear_Tree(root);

    int total_words = 0;
    int unique_words = 0;
    Parse_Text_To_Tree(std::string(buffer), root, total_words, unique_words);

    g_loaded_filename = "[Ввод с клавиатуры]";
    g_is_modified = true;

    printf("\n[OK] Данные успешно обработаны!\n");
    printf("     Прочитано слов: %d | Уникальных слов: %d\n", total_words, unique_words);
}

// ====================================
// Функции сохранения словаря в файл
// ====================================

// Рекурсивный обход дерева для сохранения форматированной таблицы
static void Save_Formatted_Table_Recursive(TreeNode* root, FILE* f, int& counter, int total_words) {
    if (root == nullptr) return;
    Save_Formatted_Table_Recursive(root->left, f, counter, total_words);
    counter++;
    double pct = (total_words > 0) ? (100.0 * root->count / total_words) : 0.0;
    fprintf(f, "| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, root->word.c_str(), root->count, pct);
    Save_Formatted_Table_Recursive(root->right, f, counter, total_words);
}

// Рекурсивный обход для сохранения простого списка пар (слово: частота)
static void Save_Word_Count_List_Recursive(TreeNode* root, FILE* f) {
    if (root == nullptr) return;
    Save_Word_Count_List_Recursive(root->left, f);
    fprintf(f, "%s: %d\n", root->word.c_str(), root->count);
    Save_Word_Count_List_Recursive(root->right, f);
}

// Рекурсивный обход для сохранения в формате CSV (слово,частота)
static void Save_CSV_Recursive(TreeNode* root, FILE* f) {
    if (root == nullptr) return;
    Save_CSV_Recursive(root->left, f);
    fprintf(f, "\"%s\",%d\n", root->word.c_str(), root->count);
    Save_CSV_Recursive(root->right, f);
}

// ====================================
// Функции работы с метками времени
// ====================================

// Получение текущей даты и времени:
// for_filename = true: "ГГГГ-ММ-ДД_ЧЧ-ММ-СС" (безопасно для имен файлов)
// for_filename = false: "ГГГГ-ММ-ДД ЧЧ:ММ:СС" (читаемый формат для отчетов)
std::string Get_Current_Timestamp(bool for_filename) {
    std::time_t now = std::time(nullptr);
    std::tm* tm_now = std::localtime(&now);
    char buf[64];
    if (tm_now != nullptr) {
        const char* fmt = for_filename ? "%Y-%m-%d_%H-%M-%S" : "%Y-%m-%d %H:%M:%S";
        std::strftime(buf, sizeof(buf), fmt, tm_now);
    } else {
        if (for_filename) {
            snprintf(buf, sizeof(buf), "unknown_time");
        } else {
            snprintf(buf, sizeof(buf), "N/A");
        }
    }
    return std::string(buf);
}

std::string Get_Current_Timestamp_For_Filename() {
    return Get_Current_Timestamp(true);
}

std::string Get_Current_Timestamp_Display() {
    return Get_Current_Timestamp(false);
}

// Программное сохранение частотного словаря в файл
bool Save_Dictionary_To_File(TreeNode* root, int format_choice, const std::string& custom_filename, std::string* out_saved_filename, const std::string& output_dir) {
    if (root == nullptr) return false;

    std::string ts_file = Get_Current_Timestamp_For_Filename();
    std::string ts_display = Get_Current_Timestamp_Display();

    std::string filename_to_use = custom_filename;
    if (filename_to_use.empty()) {
        std::filesystem::path export_dir(output_dir.empty() ? "output" : output_dir);
        std::error_code ec;
        std::filesystem::create_directories(export_dir, ec);

        std::string base_name = "";
        if (format_choice == 1) {
            base_name = "frequency_dict_report_" + ts_file + ".txt";
        } else if (format_choice == 2) {
            base_name = "frequency_dict_list_" + ts_file + ".txt";
        } else if (format_choice == 3) {
            base_name = "frequency_dict_" + ts_file + ".csv";
        } else {
            return false;
        }
        filename_to_use = (export_dir / base_name).generic_string();
    } else {
        std::filesystem::path p(filename_to_use);
        if (p.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(p.parent_path(), ec);
        }
    }

    FILE* out_file = fopen(filename_to_use.c_str(), "w");
    if (!out_file) {
        return false;
    }

    int unique_words = Get_Unique_Words_Count(root);
    int total_words = Get_Total_Words_Count(root);
    int counter = 0;

    if (format_choice == 1) {
        fprintf(out_file, "===============================================================================\n");
        fprintf(out_file, "           ЧАСТОТНЫЙ СЛОВАРЬ ТЕКСТА (БИНАРНОЕ ДЕРЕВО ПОИСКА)                  \n");
        fprintf(out_file, "===============================================================================\n");
        fprintf(out_file, "Дата и время сохранения:                 %s\n", ts_display.c_str());
        if (!g_loaded_filename.empty()) {
            fprintf(out_file, "Источник данных:                         %s\n", g_loaded_filename.c_str());
        }
        fprintf(out_file, "Всего словоупотреблений в тексте:        %d\n", total_words);
        fprintf(out_file, "Количество уникальных слов:              %d\n", unique_words);
        fprintf(out_file, "Высота бинарного дерева поиска:          %d\n", Get_Tree_Height(root));
        fprintf(out_file, "-------------------------------------------------------------------------------\n");
        fprintf(out_file, "+-------+----------------------------------+--------------+-----------+\n");
        fprintf(out_file, "|   №   | Слово                            | Частота      | Доля      |\n");
        fprintf(out_file, "+-------+----------------------------------+--------------+-----------+\n");

        Save_Formatted_Table_Recursive(root, out_file, counter, total_words);

        fprintf(out_file, "+-------+----------------------------------+--------------+-----------+\n");
        fprintf(out_file, "Всего записей в словаре: %d.\n", counter);
    } else if (format_choice == 2) {
        Save_Word_Count_List_Recursive(root, out_file);
    } else if (format_choice == 3) {
        fprintf(out_file, "Word,Frequency\n");
        Save_CSV_Recursive(root, out_file);
    }

    fclose(out_file);
    g_is_modified = false;

    if (out_saved_filename) {
        *out_saved_filename = filename_to_use;
    }

    return true;
}

// Сохранение частотного словаря в файл (с выбором формата вывода)
void Save_Data_File(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Нечего сохранять.\n");
        return;
    }

    std::string ts_file = Get_Current_Timestamp_For_Filename();
    std::string ts_display = Get_Current_Timestamp_Display();
    std::string export_dir = "output";

    printf("=== СОХРАНЕНИЕ ЧАСТОТНОГО СЛОВАРЯ В ФАЙЛ ===\n");
    printf("Метка времени:   %s\n", ts_display.c_str());
    printf("Папка экспорта:  %s/\n\n", export_dir.c_str());
    printf("Выберите формат файла для сохранения:\n");
    printf("\t1. Форматированная таблица с метаданными (отчет -> %s/frequency_dict_report_%s.txt)\n", export_dir.c_str(), ts_file.c_str());
    printf("\t2. Простой список пар «слово: частота» (список -> %s/frequency_dict_list_%s.txt)\n", export_dir.c_str(), ts_file.c_str());
    printf("\t3. Таблица CSV (таблица -> %s/frequency_dict_%s.csv)\n", export_dir.c_str(), ts_file.c_str());
    printf("\t0. Отмена\n");

    printf("\n");
    int format_choice = safe_input_int(0, 3, "Ваш выбор: ");
    if (format_choice == 0 || format_choice == -1) {
        printf("Сохранение отменено.\n");
        return;
    }

    std::string filename_to_use = "";
    if (format_choice == 1) {
        filename_to_use = export_dir + "/frequency_dict_report_" + ts_file + ".txt";
    } else if (format_choice == 2) {
        filename_to_use = export_dir + "/frequency_dict_list_" + ts_file + ".txt";
    } else if (format_choice == 3) {
        filename_to_use = export_dir + "/frequency_dict_" + ts_file + ".csv";
    }

    std::string saved_filename = "";
    if (!Save_Dictionary_To_File(root, format_choice, filename_to_use, &saved_filename, export_dir)) {
        printf("Ошибка создания файла \"%s\"!\n", filename_to_use.c_str());
        return;
    }

    int unique_words = Get_Unique_Words_Count(root);
    printf("\n[OK] Словарь успешно сохранен в файл: \"%s\"!\n", saved_filename.c_str());
    printf("     Записано уникальных слов: %d\n", unique_words);
}

// =========================
// Главное меню приложения
// =========================

void Main_Menu() {
    TreeNode* root = nullptr;
    int choice = -1;

    do {
        system("cls");
        printf("===============================================================================\n");
        printf("  ПРОГРАММА ФОРМИРОВАНИЯ И АНАЛИЗА ЧАСТОТНОГО СЛОВАРЯ ТЕКСТА НА ОСНОВЕ БДП    \n");
        printf("===============================================================================\n");

        if (g_is_modified) {
            printf(" [!] Внимание: присутствуют несохраненные изменения в словаре!\n");
        }
        if (root != nullptr) {
            printf(" Текущее состояние: словарь активен (узлов: %d, слов: %d)\n",
                   Get_Unique_Words_Count(root), Get_Total_Words_Count(root));
        } else {
            printf(" Текущее состояние: словарь пуст\n");
        }
        printf("-------------------------------------------------------------------------------\n");

        printf("\t1. Загрузка текста из файла\n");
        printf("\t2. Ввод текста с клавиатуры\n");
        printf("\t3. Просмотр словаря в алфавитном порядке\n");
        printf("\t4. Поиск частоты заданного слова\n");
        printf("\t5. Определение наиболее часто встречающегося слова (слов)\n");
        printf("\t6. Вывод слов с частотой не менее порога K\n");
        printf("\t7. Сводная статистика словаря и характеристики дерева\n");
        printf("\t8. Псевдографическая визуализация структуры дерева\n");
        printf("\t9. Сохранить частотный словарь в файл\n");
        printf("\t0. Выход из программы\n");
        printf("-------------------------------------------------------------------------------\n");

        choice = safe_input_int(0, 9, "Ваш выбор: ");

        if (choice == -1) break;

        if (choice == 0) {
            if (g_is_modified) {
                printf("\nУ вас есть несохраненные изменения в словаре!\n");
                if (safe_input_int(0, 1, "Вы уверены, что хотите выйти без сохранения? (1 - Да, 0 - Нет): ") == 0) {
                    continue;
                }
            }
            Clear_Tree(root);
            printf("\nОсвобождение памяти завершено. Завершение работы программы...\n");
            break;
        }

        system("cls");

        switch (choice) {
            case 1:
                Load_Data_File(root);
                break;
            case 2:
                Load_Data_Keyboard(root);
                break;
            case 3:
                Show_Alphabetical_Dictionary(root);
                break;
            case 4:
                Search_Word_Interactive(root);
                break;
            case 5:
                Show_Most_Frequent_Word(root);
                break;
            case 6:
                Filter_Words_By_Threshold(root);
                break;
            case 7:
                Show_Dictionary_Statistics(root);
                break;
            case 8:
                Show_Tree_Structure(root);
                break;
            case 9:
                Save_Data_File(root);
                break;
            default:
                break;
        }

        Pause_And_Return();

    } while (true);
}
