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
#include <cstdio>
#include <cctype>
#include <algorithm>
#include <cstring>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

// ============================================================================
// Глобальные переменные состояния приложения
// ============================================================================
static std::string g_loaded_filename = "";
static bool g_is_modified = false;
static int g_total_words_loaded = 0;

// ============================================================================
// Вспомогательные функции конвертации путей (Unicode <-> CP1251)
// ============================================================================

static bool Is_Ascii_String(const std::string& str) {
    for (unsigned char c : str) {
        if (c >= 0x80) return false;
    }
    return true;
}

#ifdef _WIN32
static std::string Wide_To_CP1251(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int size_needed = WideCharToMultiByte(1251, 0, wstr.data(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    if (size_needed <= 0) return "";
    std::string result((size_t)size_needed, '\0');
    WideCharToMultiByte(1251, 0, wstr.data(), (int)wstr.size(), result.data(), size_needed, nullptr, nullptr);
    return result;
}

static std::wstring CP1251_To_Wide(const std::string& str) {
    if (str.empty()) return L"";
    int size_needed = MultiByteToWideChar(1251, 0, str.data(), (int)str.size(), nullptr, 0);
    if (size_needed <= 0) return L"";
    std::wstring result((size_t)size_needed, L'\0');
    MultiByteToWideChar(1251, 0, str.data(), (int)str.size(), result.data(), size_needed);
    return result;
}

static std::string Path_To_CP1251(const std::filesystem::path& path) {
    return Wide_To_CP1251(path.wstring());
}

static std::string Path_To_Generic_CP1251(const std::filesystem::path& path) {
    return Wide_To_CP1251(path.generic_wstring());
}

static std::filesystem::path CP1251_To_Path(const std::string& str) {
    if (Is_Ascii_String(str)) {
        return std::filesystem::path(str);
    }
    return std::filesystem::path(CP1251_To_Wide(str));
}
#else
static std::string Path_To_CP1251(const std::filesystem::path& path) {
    return path.string();
}

static std::string Path_To_Generic_CP1251(const std::filesystem::path& path) {
    return path.generic_string();
}

static std::filesystem::path CP1251_To_Path(const std::string& str) {
    return std::filesystem::path(str);
}
#endif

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
// Вспомогательные функции АВЛ-балансировки и итеративного обхода БДП
// ============================================================================

static int Node_Height(const TreeNode* node) {
    return node ? node->height : 0;
}

static void Update_Node_Height(TreeNode* node) {
    if (!node) return;
    int lh = Node_Height(node->left);
    int rh = Node_Height(node->right);
    node->height = 1 + (lh > rh ? lh : rh);
}

static int Get_Balance_Factor(const TreeNode* node) {
    return node ? (Node_Height(node->left) - Node_Height(node->right)) : 0;
}

static TreeNode* Rotate_Right(TreeNode* y) {
    TreeNode* x = y->left;
    TreeNode* t2 = x->right;

    x->right = y;
    y->left = t2;

    Update_Node_Height(y);
    Update_Node_Height(x);
    return x;
}

static TreeNode* Rotate_Left(TreeNode* x) {
    TreeNode* y = x->right;
    TreeNode* t2 = y->left;

    y->left = x;
    x->right = t2;

    Update_Node_Height(x);
    Update_Node_Height(y);
    return y;
}

static TreeNode* Balance_Node(TreeNode* node) {
    Update_Node_Height(node);
    int bf = Get_Balance_Factor(node);

    // Левосторонний перекос (LL / LR)
    if (bf > 1) {
        if (Get_Balance_Factor(node->left) < 0) {
            node->left = Rotate_Left(node->left);
        }
        return Rotate_Right(node);
    }

    // Правосторонний перекос (RR / RL)
    if (bf < -1) {
        if (Get_Balance_Factor(node->right) > 0) {
            node->right = Rotate_Right(node->right);
        }
        return Rotate_Left(node);
    }

    return node;
}

// Итеративный симметричный обход (LNR) без использования рекурсии
template <typename Visitor>
static bool Traverse_InOrder_Iterative(TreeNode* root, Visitor&& visit) {
    std::vector<TreeNode*> stack;
    TreeNode* curr = root;

    while (curr != nullptr || !stack.empty()) {
        while (curr != nullptr) {
            stack.push_back(curr);
            curr = curr->left;
        }
        curr = stack.back();
        stack.pop_back();

        if (!visit(curr)) {
            return false;
        }

        curr = curr->right;
    }

    return true;
}

// ============================================================================
// Алгоритмические функции бинарного дерева поиска (АВЛ)
// ============================================================================

// Вставка слова в самобалансирующееся бинарное дерево поиска (итеративно)
void Insert_Word(TreeNode*& root, const std::string& word) {
    std::vector<TreeNode**> path;
    TreeNode** curr = &root;

    while (*curr != nullptr) {
        int cmp = Compare_Words(word, (*curr)->word);
        if (cmp == 0) {
            (*curr)->count++;
            return;
        }
        path.push_back(curr);
        if (cmp < 0) {
            curr = &((*curr)->left);
        } else {
            curr = &((*curr)->right);
        }
    }

    TreeNode* new_node = new TreeNode();
    new_node->word = word;
    new_node->count = 1;
    new_node->left = nullptr;
    new_node->right = nullptr;
    new_node->height = 1;
    *curr = new_node;

    // Восходящее обновление высот и АВЛ-балансировка вдоль пути вставки
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
        **it = Balance_Node(**it);
    }
}

// Поиск узла по ключевому слову в бинарном дереве поиска (итеративно)
TreeNode* Search_Word(TreeNode* root, const std::string& word) {
    TreeNode* curr = root;
    while (curr != nullptr) {
        int cmp = Compare_Words(word, curr->word);
        if (cmp == 0) return curr;
        curr = (cmp < 0) ? curr->left : curr->right;
    }
    return nullptr;
}

// Полное освобождение динамической памяти, занятой деревом (итеративный LRN-обход)
void Clear_Tree(TreeNode*& root) {
    if (root == nullptr) return;

    std::vector<std::pair<TreeNode*, bool>> stack;
    stack.push_back({root, false});

    while (!stack.empty()) {
        auto [node, visited] = stack.back();
        stack.pop_back();

        if (visited) {
            delete node;
        } else {
            stack.push_back({node, true});
            if (node->right != nullptr) stack.push_back({node->right, false});
            if (node->left != nullptr) stack.push_back({node->left, false});
        }
    }

    root = nullptr;
}

// Вычисление фактической высоты бинарного дерева поиска (итеративно)
int Get_Tree_Height(TreeNode* root) {
    if (root == nullptr) return 0;

    int max_depth = 0;
    std::vector<std::pair<TreeNode*, int>> stack;
    stack.push_back({root, 1});

    while (!stack.empty()) {
        auto [node, depth] = stack.back();
        stack.pop_back();

        if (depth > max_depth) {
            max_depth = depth;
        }
        if (node->left != nullptr) stack.push_back({node->left, depth + 1});
        if (node->right != nullptr) stack.push_back({node->right, depth + 1});
    }

    return max_depth;
}

// Подсчет общего количества уникальных узлов (слов) в дереве (итеративно)
int Get_Unique_Words_Count(TreeNode* root) {
    if (root == nullptr) return 0;

    int count = 0;
    std::vector<TreeNode*> stack;
    stack.push_back(root);

    while (!stack.empty()) {
        TreeNode* node = stack.back();
        stack.pop_back();
        count++;
        if (node->left != nullptr) stack.push_back(node->left);
        if (node->right != nullptr) stack.push_back(node->right);
    }

    return count;
}

// Подсчет суммарного количества всех словоупотреблений в дереве (итеративно)
int Get_Total_Words_Count(TreeNode* root) {
    if (root == nullptr) return 0;

    int total = 0;
    std::vector<TreeNode*> stack;
    stack.push_back(root);

    while (!stack.empty()) {
        TreeNode* node = stack.back();
        stack.pop_back();
        total += node->count;
        if (node->left != nullptr) stack.push_back(node->left);
        if (node->right != nullptr) stack.push_back(node->right);
    }

    return total;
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
}

// ============================================
// Функции обхода дерева и обработки данных
// ============================================

// Итеративный симметричный обход с постраничным табличным выводом
static bool Print_Table_Iterative(TreeNode* root, int& counter, int total_words, int& lines_on_page) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        counter++;
        double pct = (total_words > 0) ? (100.0 * node->count / total_words) : 0.0;
        printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, node->word.c_str(), node->count, pct);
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
        return true;
    });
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
    Print_Table_Iterative(root, counter, total_cnt, lines_on_page);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("Отображено записей: %d из %d.\n", counter, unique_cnt);
}

// Итеративный однопроходный обход для поиска максимальной частоты в дереве
static void Find_Max_Frequency(TreeNode* root, int& max_count) {
    Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        if (node->count > max_count) {
            max_count = node->count;
        }
        return true;
    });
}

// Итеративный однопроходный обход для вывода слов, имеющих максимальную частоту
static void Print_Max_Words(TreeNode* root, int max_count, int& counter, int total_words) {
    Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        if (node->count == max_count) {
            counter++;
            double pct = (total_words > 0) ? (100.0 * node->count / total_words) : 0.0;
            printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, node->word.c_str(), node->count, pct);
        }
        return true;
    });
}

// Определение и вывод наиболее часто встречающегося слова (слов)
void Show_Most_Frequent_Word(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    int max_count = 0;
    Find_Max_Frequency(root, max_count);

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
    Print_Max_Words(root, max_count, counter, total_cnt);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("Всего самых частых слов: %d.\n", counter);
}

// Итеративный обход для фильтрации слов по заданному порогу частоты K
static bool Filter_Threshold_Iterative(TreeNode* root, int threshold, int& counter, int total_words, int& lines_on_page) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        // Проверка выполнения условия фильтрации: частота >= K
        if (node->count >= threshold) {
            counter++;
            double pct = (total_words > 0) ? (100.0 * node->count / total_words) : 0.0;
            printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, node->word.c_str(), node->count, pct);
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
        return true;
    });
}

// Отображение слов, встречающихся не менее заданного числа раз (порог K)
void Filter_Words_By_Threshold(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    int total_cnt = Get_Total_Words_Count(root);
    int max_freq = 0;
    Find_Max_Frequency(root, max_freq);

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
    Filter_Threshold_Iterative(root, threshold, counter, total_cnt, lines_on_page);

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
static void Collect_Words(TreeNode* root, std::vector<std::string>& words) {
    Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        words.push_back(node->word);
        return true;
    });
}

// Интерактивный поиск заданного слова в дереве и отображение его частоты
void Search_Word_Interactive(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    std::vector<std::string> words;
    Collect_Words(root, words);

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

// Итеративный псевдографический вывод поддерева
static void Print_Tree_Greenberg_Iterative(TreeNode* root) {
    struct PrintFrame {
        std::string padding;
        std::string edge;
        TreeNode* node;
        bool has_left_sibling;
    };

    std::vector<PrintFrame> stack;
    if (root->left != nullptr) {
        stack.push_back({"", "|____[L] ", root->left, false});
    }
    if (root->right != nullptr) {
        stack.push_back({"", "|----[R] ", root->right, root->left != nullptr});
    }

    while (!stack.empty()) {
        PrintFrame frame = std::move(stack.back());
        stack.pop_back();

        TreeNode* node = frame.node;
        if (node == nullptr) continue;

        printf("%s%s\"%s\" (частота: %d)\n",
               frame.padding.c_str(),
               frame.edge.c_str(),
               node->word.c_str(),
               node->count);

        if (node->left == nullptr && node->right == nullptr) {
            // Если у листа есть левый брат уровнем ниже, продлеваем вертикальную черту связи
            if (frame.has_left_sibling) {
                printf("%s|\n", frame.padding.c_str());
            }
        } else {
            std::string new_padding = frame.padding + (frame.has_left_sibling ? "|    " : "     ");
            if (node->left != nullptr) {
                stack.push_back({new_padding, "|____[L] ", node->left, false});
            }
            if (node->right != nullptr) {
                stack.push_back({new_padding, "|----[R] ", node->right, node->left != nullptr});
            }
        }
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
    Print_Tree_Greenberg_Iterative(root);
}

// Итеративный однопроходный поиск минимальной частоты в дереве
static void Find_Min_Frequency(TreeNode* root, int& min_count) {
    Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        if (node->count < min_count) {
            min_count = node->count;
        }
        return true;
    });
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
    Find_Max_Frequency(root, max_freq);

    int min_freq = (root != nullptr) ? root->count : 0;
    Find_Min_Frequency(root, min_freq);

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
    std::vector<std::filesystem::path> search_dirs = { ".", "data", "tests", "../data", "../tests" };
    std::vector<std::filesystem::path> txt_files;

    for (const auto& dir : search_dirs) {
        std::error_code ec;
        if (std::filesystem::exists(dir, ec) && !ec && std::filesystem::is_directory(dir, ec) && !ec) {
            for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
                if (ec) break;
                std::error_code file_ec;
                if (!entry.is_regular_file(file_ec) || file_ec) {
                    continue;
                }

                std::wstring ext = entry.path().extension().wstring();
                for (wchar_t& ch : ext) {
                    if (ch >= L'A' && ch <= L'Z') {
                        ch = (wchar_t)(ch + (L'a' - L'A'));
                    }
                }
                if (ext != L".txt") {
                    continue;
                }

                std::wstring wname = entry.path().filename().wstring();
                // Пропуск выходных сохраненных словарей
                if (wname.starts_with(L"frequency_dict") || wname.starts_with(L"dictionary")) {
                    continue;
                }

                std::filesystem::path norm_path = entry.path().lexically_normal();
                // Исключение дубликатов
                if (std::find(txt_files.begin(), txt_files.end(), norm_path) == txt_files.end()) {
                    txt_files.push_back(norm_path);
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
        std::string display_path = Path_To_CP1251(txt_files[i]);
        printf("\t%zu. %s\n", i + 1, display_path.c_str());
    }
    printf("\t0. Отмена\n");

    printf("\n");
    int choice = safe_input_int(0, (int)txt_files.size(), "Выберите номер файла: ");
    if (choice == 0 || choice == -1) {
        printf("Загрузка отменена.\n");
        return;
    }

    const std::filesystem::path& target_path = txt_files[choice - 1];
    std::string display_path = Path_To_CP1251(target_path);

    // Передача std::filesystem::path напрямую в ifstream сохраняет поддержку Unicode/кириллицы в именах файлов
    std::ifstream in_file(target_path, std::ios::binary);
    if (!in_file.is_open()) {
        printf("Ошибка открытия файла \"%s\"!\n", display_path.c_str());
        return;
    }

    std::stringstream buffer;
    buffer << in_file.rdbuf();
    if (in_file.bad()) {
        printf("Ошибка чтения файла \"%s\"!\n", display_path.c_str());
        return;
    }
    std::string text_content = buffer.str();
    in_file.close();

    if (text_content.empty()) {
        printf("Выбранный файл \"%s\" пуст!\n", display_path.c_str());
        return;
    }

    // Построение нового дерева во временной структуре, чтобы не потерять текущий словарь при тексте без слов
    TreeNode* new_root = nullptr;
    int total_words = 0;
    int unique_words = 0;
    Parse_Text_To_Tree(text_content, new_root, total_words, unique_words);

    if (new_root == nullptr || total_words == 0) {
        Clear_Tree(new_root);
        if (root != nullptr) {
            printf("\n[-] В файле \"%s\" не найдено ни одного слова. Текущий словарь сохранен без изменений.\n", display_path.c_str());
        } else {
            printf("\n[-] В файле \"%s\" не найдено ни одного слова.\n", display_path.c_str());
        }
        return;
    }

    // Очистка предыдущего дерева только после успешного формирования нового словаря
    Clear_Tree(root);
    root = new_root;

    g_loaded_filename = display_path;
    g_is_modified = false;
    g_total_words_loaded = total_words;

    printf("\n[OK] Текст успешно загружен из файла \"%s\"!\n", display_path.c_str());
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

    // Построение нового дерева во временной структуре, чтобы не потерять текущий словарь при вводе без слов
    TreeNode* new_root = nullptr;
    int total_words = 0;
    int unique_words = 0;
    Parse_Text_To_Tree(std::string(buffer), new_root, total_words, unique_words);

    if (new_root == nullptr || total_words == 0) {
        Clear_Tree(new_root);
        if (root != nullptr) {
            printf("\n[-] Во введенном тексте не найдено ни одного слова. Текущий словарь сохранен без изменений.\n");
        } else {
            printf("\n[-] Во введенном тексте не найдено ни одного слова.\n");
        }
        return;
    }

    Clear_Tree(root);
    root = new_root;

    g_loaded_filename = "[Ввод с клавиатуры]";
    g_is_modified = true;
    g_total_words_loaded = total_words;

    printf("\n[OK] Данные успешно обработаны!\n");
    printf("     Прочитано слов: %d | Уникальных слов: %d\n", total_words, unique_words);
}

// ====================================
// Функции сохранения словаря в файл
// ====================================

// Итеративный обход дерева для сохранения форматированной таблицы
static bool Save_Formatted_Table(TreeNode* root, FILE* f, int& counter, int total_words) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        counter++;
        double pct = (total_words > 0) ? (100.0 * node->count / total_words) : 0.0;
        return fprintf(f, "| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, node->word.c_str(), node->count, pct) >= 0;
    });
}

// Итеративный обход для сохранения простого списка пар (слово: частота)
static bool Save_Word_Count_List(TreeNode* root, FILE* f) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        return fprintf(f, "%s: %d\n", node->word.c_str(), node->count) >= 0;
    });
}

// Итеративный обход для сохранения в формате CSV (слово,частота)
static bool Save_CSV(TreeNode* root, FILE* f) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        return fprintf(f, "\"%s\",%d\n", node->word.c_str(), node->count) >= 0;
    });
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
    if (format_choice < 1 || format_choice > 3) return false;

    std::string ts_file = Get_Current_Timestamp_For_Filename();
    std::string ts_display = Get_Current_Timestamp_Display();

    std::string filename_to_use = custom_filename;
    std::filesystem::path target_path;
    if (filename_to_use.empty()) {
        std::string dir_str = output_dir.empty() ? "output" : output_dir;
        std::filesystem::path export_dir = CP1251_To_Path(dir_str);
        std::error_code ec;
        std::filesystem::create_directories(export_dir, ec);

        std::string base_name = "";
        if (format_choice == 1) {
            base_name = "frequency_dict_report_" + ts_file + ".txt";
        } else if (format_choice == 2) {
            base_name = "frequency_dict_list_" + ts_file + ".txt";
        } else if (format_choice == 3) {
            base_name = "frequency_dict_" + ts_file + ".csv";
        }
        target_path = export_dir / base_name;
        filename_to_use = Path_To_Generic_CP1251(target_path);
    } else {
        target_path = CP1251_To_Path(filename_to_use);
        if (target_path.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(target_path.parent_path(), ec);
        }
    }

    FILE* out_file = nullptr;
#ifdef _WIN32
    if (Is_Ascii_String(filename_to_use)) {
        out_file = fopen(filename_to_use.c_str(), "w");
    } else {
        out_file = _wfopen(target_path.c_str(), L"w");
    }
#else
    out_file = fopen(filename_to_use.c_str(), "w");
#endif
    if (!out_file) {
        return false;
    }

    int unique_words = Get_Unique_Words_Count(root);
    int total_words = Get_Total_Words_Count(root);
    int counter = 0;
    bool write_ok = true;

    if (format_choice == 1) {
        if (fprintf(out_file, "===============================================================================\n") < 0 ||
            fprintf(out_file, "           ЧАСТОТНЫЙ СЛОВАРЬ ТЕКСТА (БИНАРНОЕ ДЕРЕВО ПОИСКА)                  \n") < 0 ||
            fprintf(out_file, "===============================================================================\n") < 0 ||
            fprintf(out_file, "Дата и время сохранения:                 %s\n", ts_display.c_str()) < 0) {
            write_ok = false;
        }
        if (write_ok && !g_loaded_filename.empty()) {
            if (fprintf(out_file, "Источник данных:                         %s\n", g_loaded_filename.c_str()) < 0) {
                write_ok = false;
            }
        }
        if (write_ok) {
            if (fprintf(out_file, "Всего словоупотреблений в тексте:        %d\n", total_words) < 0 ||
                fprintf(out_file, "Количество уникальных слов:              %d\n", unique_words) < 0 ||
                fprintf(out_file, "Высота бинарного дерева поиска:          %d\n", Get_Tree_Height(root)) < 0 ||
                fprintf(out_file, "-------------------------------------------------------------------------------\n") < 0 ||
                fprintf(out_file, "+-------+----------------------------------+--------------+-----------+\n") < 0 ||
                fprintf(out_file, "|   №   | Слово                            | Частота      | Доля      |\n") < 0 ||
                fprintf(out_file, "+-------+----------------------------------+--------------+-----------+\n") < 0) {
                write_ok = false;
            }
        }

        if (write_ok && !Save_Formatted_Table(root, out_file, counter, total_words)) {
            write_ok = false;
        }

        if (write_ok) {
            if (fprintf(out_file, "+-------+----------------------------------+--------------+-----------+\n") < 0 ||
                fprintf(out_file, "Всего записей в словаре: %d.\n", counter) < 0) {
                write_ok = false;
            }
        }
    } else if (format_choice == 2) {
        if (!Save_Word_Count_List(root, out_file)) {
            write_ok = false;
        }
    } else if (format_choice == 3) {
        if (fprintf(out_file, "Word,Frequency\n") < 0 || !Save_CSV(root, out_file)) {
            write_ok = false;
        }
    }

    if (ferror(out_file) != 0) {
        write_ok = false;
    }
    if (fclose(out_file) != 0) {
        write_ok = false;
    }

    if (!write_ok) {
        return false;
    }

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
        printf("Ошибка сохранения файла \"%s\"!\n", filename_to_use.c_str());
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
