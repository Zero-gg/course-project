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
#include <iomanip>
#include <filesystem>
#include <conio.h>
#include <cmath>
#include <ctime>
#include <cstdio>
#include <cctype>
#include <algorithm>
#include <cstring>
#include <mutex>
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
static std::string g_loaded_filename = ""; // Имя (или источник) последнего загруженного текста
static bool g_is_modified = false;         // Флаг наличия несохраненных данных в словаре
static std::mutex g_export_mutex;          // Мьютекс для потокобезопасного подбора имени и записи файла

// ============================================================================
// Вспомогательные функции конвертации путей (Unicode <-> CP1251)
// ============================================================================

// Проверка, состоит ли строка исключительно из стандартных 7-битных ASCII-символов
static bool Is_Ascii_String(const std::string& str) {
    for (unsigned char c : str) {
        if (c >= 0x80) return false; // Обнаружен байт за пределами ASCII (например, кириллица)
    }
    return true;
}

#ifdef _WIN32
// Преобразование широкой строки UTF-16 (std::wstring) в однобайтовую кодировку Windows-1251
static std::string Wide_To_CP1251(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    // Первый вызов WinAPI: вычисление необходимого размера буфера в байтах
    int size_needed = WideCharToMultiByte(1251, 0, wstr.data(), (int)wstr.size(), nullptr, 0, nullptr, nullptr);
    if (size_needed <= 0) return "";
    // Второй вызов WinAPI: непосредственная конвертация символов в CP1251
    std::string result((size_t)size_needed, '\0');
    WideCharToMultiByte(1251, 0, wstr.data(), (int)wstr.size(), result.data(), size_needed, nullptr, nullptr);
    return result;
}

// Преобразование строки из кодировки Windows-1251 в широкую строку UTF-16 (std::wstring)
static std::wstring CP1251_To_Wide(const std::string& str) {
    if (str.empty()) return L"";
    // Первый вызов WinAPI: вычисление количества широких символов для результирующей строки
    int size_needed = MultiByteToWideChar(1251, 0, str.data(), (int)str.size(), nullptr, 0);
    if (size_needed <= 0) return L"";
    // Второй вызов WinAPI: непосредственная конвертация строки в UTF-16
    std::wstring result((size_t)size_needed, L'\0');
    MultiByteToWideChar(1251, 0, str.data(), (int)str.size(), result.data(), size_needed);
    return result;
}

// Преобразование файлового пути в строку CP1251 с системными разделителями для вывода в консоль
static std::string Path_To_CP1251(const std::filesystem::path& path) {
    return Wide_To_CP1251(path.wstring());
}

// Преобразование файлового пути в строку CP1251 с универсальными разделителями '/'
static std::string Path_To_Generic_CP1251(const std::filesystem::path& path) {
    return Wide_To_CP1251(path.generic_wstring());
}

// Преобразование строки пути в кодировке CP1251 в объект std::filesystem::path
static std::filesystem::path CP1251_To_Path(const std::string& str) {
    // Быстрый путь для ASCII-имен без дополнительной перекодировки
    if (Is_Ascii_String(str)) {
        return std::filesystem::path(str);
    }
    // Для путей с кириллицей используем UTF-16, чтобы корректно работать с файловой системой Windows
    return std::filesystem::path(CP1251_To_Wide(str));
}
#else
// Преобразование файлового пути в строку (запасная реализация для не-Windows платформ)
static std::string Path_To_CP1251(const std::filesystem::path& path) {
    return path.string();
}

// Преобразование файлового пути в универсальный строковый формат (не-Windows)
static std::string Path_To_Generic_CP1251(const std::filesystem::path& path) {
    return path.generic_string();
}

// Построение объекта std::filesystem::path из строки (не-Windows)
static std::filesystem::path CP1251_To_Path(const std::string& str) {
    return std::filesystem::path(str);
}
#endif

// ============================================================================
// Вспомогательные функции обработки текста и нормализации
// ============================================================================

// Проверка, является ли символ буквой (русской в CP1251 или латинской)
bool Is_Letter(unsigned char c) {
    // Латинские буквы ASCII (a-z, A-Z)
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return true;
    // Русские буквы в CP1251: диапазон А-я (0xC0..0xFF), а также отдельные коды Ё (0xA8) и ё (0xB8)
    if (c >= 0xC0 || c == 0xA8 || c == 0xB8) return true;
    return false;
}

// Приведение символа к нижнему регистру (с поддержкой кириллицы CP1251)
char To_Lower_Char(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return (char)(c + 0x20);     // Латиница: A-Z -> a-z
    if (c >= 0xC0 && c <= 0xDF) return (char)(c + 0x20);   // Кириллица CP1251: А-Я -> а-я
    if (c == 0xA8) return (char)0xB8;                      // Особый случай CP1251: Ё -> ё
    return (char)c;
}

// Получение ранга символа для алфавитной сортировки (латиница + кириллица с буквой Ё)
// В CP1251 код буквы 'ё' (0xB8) стоит вне диапазона 'а'-'я' (0xE0..0xFF), поэтому
// функция задает явный порядок: дефис < латиница (a-z) < кириллица (а..е, ё, ж..я) < прочие
int Get_Char_Rank(unsigned char c) {
    if (c == '-') return 1;                      // Дефис в составных словах имеет минимальный ранг
    if (c >= 'a' && c <= 'z') return c - 0x57;   // Латиница a-z -> ранги 10..35
    if (c >= 0xE0 && c <= 0xE5) return c - 0x7c; // Кириллица а-е -> ранги 100..105
    if (c == 0xB8) return 0x6A;                  // Буква 'ё' -> ранг 106 (строго между 'е' и 'ж')
    if (c > 0xE5) return c - 0x7b;               // Кириллица ж-я -> ранги 107..132 (сдвиг на +1 под 'ё')
    return c + 0x12c;                            // Прочие символы располагаются после всех букв (300+)
}

// Лексикографическое сравнение двух слов с учетом алфавитного порядка
// Возвращает < 0, если a < b; > 0, если a > b; 0, если слова полностью совпадают
int Compare_Words(const std::string& a, const std::string& b) {
    size_t min_len = (a.length() < b.length()) ? a.length() : b.length();
    // Посимвольное сравнение по таблице рангов до длины более короткого слова
    for (size_t i = 0; i < min_len; ++i) {
        int rank_a = Get_Char_Rank((unsigned char)a[i]);
        int rank_b = Get_Char_Rank((unsigned char)b[i]);
        if (rank_a != rank_b) {
            return rank_a - rank_b;
        }
    }
    // Если одно слово является префиксом другого, более короткое считается меньшим
    if (a.length() < b.length()) return -1;
    if (a.length() > b.length()) return 1;
    return 0;
}

// ============================================================================
// Вспомогательные функции АВЛ-балансировки и итеративного обхода БДП
// ============================================================================

// Безопасное получение высоты узла (для пустого указателя высота равна 0)
static int Node_Height(const TreeNode* node) {
    return node ? node->height : 0;
}

// Пересчет поля height узла на основе актуальных высот его левого и правого поддеревьев
static void Update_Node_Height(TreeNode* node) {
    if (!node) return;
    int lh = Node_Height(node->left);  // Высота левого поддерева
    int rh = Node_Height(node->right); // Высота правого поддерева
    node->height = 1 + (lh > rh ? lh : rh);
}

// Вычисление фактора балансировки узла: разность высот левого и правого поддеревьев
// Значения в диапазоне [-1, 1] соответствуют сбалансированному АВЛ-узлу
static int Get_Balance_Factor(const TreeNode* node) {
    return node ? (Node_Height(node->left) - Node_Height(node->right)) : 0;
}

// Малый правый поворот вокруг узла y (устраняет левосторонний перекос LL)
// Возвращает указатель на новый корень повернутого поддерева (x)
static TreeNode* Rotate_Right(TreeNode* y) {
    TreeNode* x = y->left;   // Новый корень поддерева
    TreeNode* t2 = x->right; // Промежуточное поддерево, переносимое к y

    // Перестройка связей: y становится правым потомком x
    x->right = y;
    y->left = t2;

    // Обновление высот строго снизу вверх: сначала старый корень y, затем новый корень x
    Update_Node_Height(y);
    Update_Node_Height(x);
    return x;
}

// Малый левый поворот вокруг узла x (устраняет правосторонний перекос RR)
// Возвращает указатель на новый корень повернутого поддерева (y)
static TreeNode* Rotate_Left(TreeNode* x) {
    TreeNode* y = x->right; // Новый корень поддерева
    TreeNode* t2 = y->left; // Промежуточное поддерево, переносимое к x

    // Перестройка связей: x становится левым потомком y
    y->left = x;
    x->right = t2;

    // Обновление высот строго снизу вверх: сначала старый корень x, затем новый корень y
    Update_Node_Height(x);
    Update_Node_Height(y);
    return y;
}

// Проверка баланса узла и выполнение малого или большого АВЛ-поворота при нарушении |bf| > 1
static TreeNode* Balance_Node(TreeNode* node) {
    Update_Node_Height(node);
    int bf = Get_Balance_Factor(node);

    // Левосторонний перекос (LL / LR)
    if (bf > 1) {
        // Если левый потомок перевешивает вправо (LR-случай), сначала делаем малый левый поворот
        if (Get_Balance_Factor(node->left) < 0) {
            node->left = Rotate_Left(node->left);
        }
        return Rotate_Right(node);
    }

    // Правосторонний перекос (RR / RL)
    if (bf < -1) {
        // Если правый потомок перевешивает влево (RL-случай), сначала делаем малый правый поворот
        if (Get_Balance_Factor(node->right) > 0) {
            node->right = Rotate_Right(node->right);
        }
        return Rotate_Left(node);
    }

    // Узел уже сбалансирован, повороты не требуются
    return node;
}

// Итеративный симметричный обход (LNR) без использования рекурсии
// Посещает узлы в строго алфавитном порядке; возвращает false, если visit запросил прерывание
template <typename Visitor>
static bool Traverse_InOrder_Iterative(TreeNode* root, Visitor&& visit) {
    std::vector<TreeNode*> stack; // Явный стек отложенных узлов для обхода без риска переполнения стека вызовов
    TreeNode* curr = root;

    while (curr != nullptr || !stack.empty()) {
        // Спуск до самого левого (лексикографически наименьшего) узла текущего поддерева
        while (curr != nullptr) {
            stack.push_back(curr);
            curr = curr->left;
        }
        // Извлечение очередного узла с вершины стека
        curr = stack.back();
        stack.pop_back();

        // Вызов пользовательского обработчика; возврат false досрочно останавливает обход
        if (!visit(curr)) {
            return false;
        }

        // Переход к правому поддереву обработанного узла
        curr = curr->right;
    }

    return true;
}

// ============================================================================
// Алгоритмические функции бинарного дерева поиска (АВЛ)
// ============================================================================

// Вставка слова в самобалансирующееся бинарное дерево поиска (итеративно)
// Если слово уже присутствует в дереве, увеличивается его счетчик count;
// иначе создается новый листовой узел и выполняется восходящая АВЛ-балансировка.
void Insert_Word(TreeNode*& root, const std::string& word) {
    if (word.empty()) return;

    std::vector<TreeNode**> path; // Путь ссылок на пройденные узлы для обратного прохода балансировки
    TreeNode** curr = &root;      // Указатель на текущий указатель-ссылку (корень или поле left/right родителя)

    // Спуск по дереву в поисках места вставки или существующего узла с таким же ключом
    while (*curr != nullptr) {
        int cmp = Compare_Words(word, (*curr)->word);
        if (cmp == 0) {
            // Слово уже есть в словаре: увеличиваем частоту, структура дерева не меняется
            (*curr)->count++;
            return;
        }
        // Запоминаем ссылку на текущий узел перед спуском к потомку
        path.push_back(curr);
        if (cmp < 0) {
            curr = &((*curr)->left);  // Искомое слово меньше -> переход в левое поддерево
        } else {
            curr = &((*curr)->right); // Искомое слово больше -> переход в правое поддерево
        }
    }

    // Выделение динамической памяти и инициализация нового листового узла
    TreeNode* new_node = new TreeNode();
    new_node->word = word;
    new_node->count = 1;
    new_node->left = nullptr;
    new_node->right = nullptr;
    new_node->height = 1;
    *curr = new_node;

    // Восходящее обновление высот и АВЛ-балансировка вдоль пути вставки (от родителя к корню)
    for (auto it = path.rbegin(); it != path.rend(); ++it) {
        **it = Balance_Node(**it);
    }
}

// Поиск узла по ключевому слову в бинарном дереве поиска (итеративно, за O(log N))
TreeNode* Search_Word(TreeNode* root, const std::string& word) {
    TreeNode* curr = root;
    while (curr != nullptr) {
        int cmp = Compare_Words(word, curr->word);
        if (cmp == 0) return curr;                  // Узел с искомым словом найден
        curr = (cmp < 0) ? curr->left : curr->right; // Выбор направления спуска по результату сравнения
    }
    return nullptr; // Слово отсутствует в дереве
}

// Полное освобождение динамической памяти, занятой деревом (итеративный LRN-обход)
// Использует явный стек пар (узел, флаг готовности к удалению), чтобы удалять потомков раньше родителя
void Clear_Tree(TreeNode*& root) {
    if (root == nullptr) return;

    std::vector<std::pair<TreeNode*, bool>> stack;
    stack.push_back({root, false});

    while (!stack.empty()) {
        auto [node, visited] = stack.back();
        stack.pop_back();

        if (visited) {
            // Оба поддерева уже удалены — безопасно освобождаем сам узел
            delete node;
        } else {
            // Помещаем узел обратно с флагом visited = true, а поверх него — его потомков
            stack.push_back({node, true});
            if (node->right != nullptr) stack.push_back({node->right, false});
            if (node->left != nullptr) stack.push_back({node->left, false});
        }
    }

    root = nullptr; // Сброс корневого указателя для предотвращения висячей ссылки
}

// Вычисление фактической высоты бинарного дерева поиска (итеративный DFS со стеком)
int Get_Tree_Height(TreeNode* root) {
    if (root == nullptr) return 0;

    int max_depth = 0;                           // Наибольшая достигнутая глубина от корня
    std::vector<std::pair<TreeNode*, int>> stack; // Стек пар (указатель на узел, уровень глубины)
    stack.push_back({root, 1});

    while (!stack.empty()) {
        auto [node, depth] = stack.back();
        stack.pop_back();

        // Обновление максимальной зафиксированной глубины
        if (depth > max_depth) {
            max_depth = depth;
        }
        // Добавление потомков в стек с инкрементом глубины
        if (node->left != nullptr) stack.push_back({node->left, depth + 1});
        if (node->right != nullptr) stack.push_back({node->right, depth + 1});
    }

    return max_depth;
}

// Подсчет общего количества уникальных узлов (слов) в дереве (итеративный обход)
int Get_Unique_Words_Count(TreeNode* root) {
    if (root == nullptr) return 0;

    int count = 0; // Счетчик посещенных узлов дерева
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

// Подсчет суммарного количества всех словоупотреблений в дереве (итеративный обход)
int Get_Total_Words_Count(TreeNode* root) {
    if (root == nullptr) return 0;

    int total = 0; // Аккумулятор суммы счетчиков count по всем узлам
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
// Выделяет слова (включая составные через дефис), нормализует их к нижнему регистру
// и обновляет выходные счетчики total_words и unique_words.
void Parse_Text_To_Tree(const std::string& text, TreeNode*& root, int& total_words, int& unique_words) {
    total_words = 0;
    std::string current_word = ""; // Буфер для накопления символов текущего слова
    size_t len = text.length();

    // Посимвольный проход по входному тексту
    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (Is_Letter(c)) {
            // Буква переводится в нижний регистр и добавляется к текущему слову
            current_word += To_Lower_Char(c);
        } else if (c == '-') {
            // Дефис включается в слово только если он стоит внутри составного слова (между буквами)
            if (!current_word.empty() && (i + 1 < len) && Is_Letter((unsigned char)text[i + 1])) {
                current_word += '-';
            } else {
                // Одиночный или завершающий дефис (тире) трактуется как разделитель слов
                if (!current_word.empty()) {
                    Insert_Word(root, current_word);
                    total_words++;
                    current_word.clear();
                }
            }
        } else {
            // Любой небуквенный символ (пробел, знак препинания, цифра) завершает накопленное слово
            if (!current_word.empty()) {
                Insert_Word(root, current_word);
                total_words++;
                current_word.clear();
            }
        }
    }

    // Фиксация последнего слова, если текст заканчивается буквой без завершающего разделителя
    if (!current_word.empty()) {
        Insert_Word(root, current_word);
        total_words++;
        current_word.clear();
    }

    // Подсчет итогового числа уникальных слов (узлов) в сформированном дереве
    unique_words = Get_Unique_Words_Count(root);
}

// ============================================
// Функции обхода дерева и обработки данных
// ============================================

// Вспомогательная пауза между страницами таблицы (возвращает false при прерывании)
static bool Wait_For_Next_Page() {
    // Закрытие рамки текущей страницы и вывод подсказки навигации
    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("Нажмите любую клавишу для продолжения (или '0' для возврата в меню)... ");
    fflush(stdout);

    // Цикл ожидания нажатия клавиши для перелистывания или отмены вывода
    while (true) {
        int key = _getch();
        if (key == 0 || (key == 224 && _kbhit())) {
            _getch(); // Считываем второй байт расширенной клавиши, чтобы не пролистать 2 страницы
            break;
        }
        if (key == 3) {
            continue; // Ctrl+C - игнорируем, не прерывая процесс
        }
        // Досрочный выход из постраничного просмотра по '0' или EOF/Ctrl+Z
        if (key == '0' || key == EOF || key == 26) {
            printf("\nВывод прерван пользователем.\n");
            return false;
        }
        break;
    }

    // Печать шапки таблицы для новой страницы
    printf("\n\n+-------+----------------------------------+--------------+-----------+\n");
    printf("|   №   | Слово                            | Частота      | Доля      |\n");
    printf("+-------+----------------------------------+--------------+-----------+\n");
    return true;
}

// Итеративный симметричный обход с постраничным табличным выводом (по 25 строк на страницу)
static bool Print_Table_Iterative(TreeNode* root, int& counter, int total_words, int& lines_on_page) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        // Запрашиваем переход на следующую страницу только если действительно есть следующая запись
        if (lines_on_page >= 25) {
            if (!Wait_For_Next_Page()) {
                return false; // Пользователь прервал просмотр таблицы
            }
            lines_on_page = 0;
        }

        // Расчет процентной доли текущего слова от общего числа словоупотреблений
        counter++;
        double pct = (total_words > 0) ? (100.0 * node->count / total_words) : 0.0;
        printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, node->word.c_str(), node->count, pct);
        lines_on_page++;
        return true;
    });
}

// Отображение всех слов словаря в алфавитном порядке (LNR-обход БДП)
void Show_Alphabetical_Dictionary(TreeNode* root) {
    // Проверка словаря на пустоту перед отображением
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    // Подсчет сводных метрик для шапки таблицы
    int unique_cnt = Get_Unique_Words_Count(root);
    int total_cnt = Get_Total_Words_Count(root);

    printf("=== ЧАСТОТНЫЙ СЛОВАРЬ (В АЛФАВИТНОМ ПОРЯДКЕ) ===\n");
    printf("Уникальных слов (узлов): %d | Всего словоупотреблений: %d\n\n", unique_cnt, total_cnt);

    printf("+-------+----------------------------------+--------------+-----------+\n");
    printf("|   №   | Слово                            | Частота      | Доля      |\n");
    printf("+-------+----------------------------------+--------------+-----------+\n");

    int counter = 0;       // Порядковый номер выведенной записи
    int lines_on_page = 0; // Счетчик строк на текущей странице
    bool completed = Print_Table_Iterative(root, counter, total_cnt, lines_on_page);

    // Печать нижней границы таблицы только если вывод не был прерван на паузе (где рамка уже закрыта)
    if (completed) {
        printf("+-------+----------------------------------+--------------+-----------+\n");
    }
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

// Итеративный однопроходный обход для вывода всех слов, имеющих максимальную частоту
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

// Определение и вывод наиболее часто встречающегося слова (или нескольких слов при равенстве частот)
void Show_Most_Frequent_Word(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    // Этап 1: поиск максимального значения частоты среди всех узлов дерева
    int max_count = 0;
    Find_Max_Frequency(root, max_count);

    if (max_count == 0) {
        printf("В словаре нет записей.\n");
        return;
    }

    // Этап 2: вывод всех слов с найденной максимальной частотой в алфавитном порядке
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

// Итеративный обход для фильтрации слов по заданному порогу частоты K с постраничным выводом
static bool Filter_Threshold_Iterative(TreeNode* root, int threshold, int& counter, int total_words, int& lines_on_page) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        // Проверка выполнения условия фильтрации: частота >= K
        if (node->count >= threshold) {
            // Перелистывание таблицы каждые 25 подходящих записей
            if (lines_on_page >= 25) {
                if (!Wait_For_Next_Page()) {
                    return false;
                }
                lines_on_page = 0;
            }

            counter++;
            double pct = (total_words > 0) ? (100.0 * node->count / total_words) : 0.0;
            printf("| %-5d | %-32s | %-12d | %-8.2f%% |\n", counter, node->word.c_str(), node->count, pct);
            lines_on_page++;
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

    // Вычисление общего числа слов и верхней границы для ввода порога K
    int total_cnt = Get_Total_Words_Count(root);
    int max_freq = 0;
    Find_Max_Frequency(root, max_freq);

    printf("=== ФИЛЬТРАЦИЯ СЛОВ ПО ПОРОГУ ЧАСТОТЫ (COUNT >= K) ===\n");
    printf("Общее число словоупотреблений: %d | Максимальная частота в словаре: %d\n\n", total_cnt, max_freq);

    // Запрос минимального порога K с ограничением сверху максимальной частотой в словаре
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
    bool completed = Filter_Threshold_Iterative(root, threshold, counter, total_cnt, lines_on_page);

    if (completed) {
        printf("+-------+----------------------------------+--------------+-----------+\n");
    }
    // Вывод итогового количества найденных слов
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
// Поддерживает поиск как по введенному слову (без учета регистра), так и по его номеру в списке
void Search_Word_Interactive(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    // Сбор всех уникальных слов в алфавитном порядке для отображения подсказки и выбора по индексу
    std::vector<std::string> words;
    Collect_Words(root, words);

    printf("=== ПОИСК СЛОВА В ЧАСТОТНОМ СЛОВАРЕ ===\n");
    printf("Слова, содержащиеся в словаре (всего уникальных: %zu):\n\n", words.size());

    // Вывод первых 45 слов компактной таблицей в 3 колонки
    const size_t max_display = 45;
    size_t display_count = (words.size() > max_display) ? max_display : words.size();

    for (size_t i = 0; i < display_count; ++i) {
        printf(" [%2zu] %-19.19s ", i + 1, words[i].c_str());
        if ((i + 1) % 3 == 0 || i + 1 == display_count) {
            printf("\n");
        }
    }
    if (words.size() > max_display) {
        printf(" ... и еще %zu слов (полный алфавитный список доступен в пункте 3 меню)\n", words.size() - max_display);
    }
    printf("-------------------------------------------------------------------------------\n");
    printf("Подсказка: вы можете ввести искомое слово или его номер из списка выше.\n");

    int total_cnt = Get_Total_Words_Count(root);

    // Основной цикл интерактивных поисковых запросов до ввода пустой строки
    while (true) {
        printf("\nВведите слово или номер из списка (Enter - возврат в меню): ");

        char buf[256];
        // Считывание запроса без пробелов; пустая строка завершает режим поиска
        if (!safe_input_string(buf, sizeof(buf), false) || strlen(buf) == 0) {
            printf("Поиск завершен.\n");
            break;
        }

        std::string input_str(buf);
        // Определение типа ввода: если все символы — цифры, трактуем строку как номер слова в списке
        bool is_number = true;
        for (char c : input_str) {
            if (!isdigit((unsigned char)c)) {
                is_number = false;
                break;
            }
        }

        std::string search_str = "";
        // Обработка выбора слова по его порядковому номеру (с защитой от выхода за диапазон и переполнения)
        if (is_number && !input_str.empty()) {
            try {
                size_t idx = std::stoull(input_str);
                if (idx >= 1 && idx <= words.size()) {
                    search_str = words[idx - 1];
                    printf("Выбран номер [%zu] -> \"%s\"\n", idx, search_str.c_str());
                } else {
                    printf("[-] Номер %zu вне диапазона (1 - %zu).\n", idx, words.size());
                    continue;
                }
            } catch (...) {
                // Перехват std::out_of_range при вводе слишком большого числа
                printf("[-] Номер \"%s\" вне диапазона (1 - %zu).\n", input_str.c_str(), words.size());
                continue;
            }
        }

        // Если введено текстовое слово — приводим его к нижнему регистру для соответствия ключам БДП
        if (!is_number) {
            // Приведение символов к нижнему регистру
            for (char c : input_str) {
                search_str += To_Lower_Char((unsigned char)c);
            }
        }

        // Выполнение поиска узла в АВЛ-дереве и вывод результатов
        TreeNode* found = Search_Word(root, search_str);
        if (found != nullptr) {
            double pct = (total_cnt > 0) ? (100.0 * found->count / total_cnt) : 0.0;
            printf("\n[+] Слово \"%s\" НАЙДЕНО в словаре:\n", found->word.c_str());
            printf("    - Частота встречаемости: %d раз(а)\n", found->count);
            printf("    - Относительная частота: %.4f%% от всех словоупотреблений\n", pct);
        } else {
            printf("\n[-] Слово \"%s\" НЕ НАЙДЕНО в частотном словаре.\n", search_str.c_str());
        }
    }
}

// Итеративный псевдографический вывод поддерева (правая ветвь сверху, левая снизу)
static void Print_Tree_Greenberg_Iterative(TreeNode* root) {
    // Кадр стека для отрисовки одного узла с его префиксом-отступом и символом ветви
    struct PrintFrame {
        std::string padding;   // Накопленный отступ и вертикальные линии от родительских уровней
        std::string edge;      // Префикс ребра ("|----[R] " или "|____[L] ")
        TreeNode* node;        // Указатель на отображаемый узел
        bool has_left_sibling; // Признак наличия левого брата у того же родителя (для продления линии '|')
    };

    std::vector<PrintFrame> stack;
    // Кладем в стек сначала левого потомка, затем правого, чтобы правый извлекался и печатался первым
    if (root->left != nullptr) {
        stack.push_back({"", "|____[L] ", root->left, false});
    }
    if (root->right != nullptr) {
        stack.push_back({"", "|----[R] ", root->right, root->left != nullptr});
    }

    // Пошаговая отрисовка узлов дерева из явного стека
    while (!stack.empty()) {
        PrintFrame frame = std::move(stack.back());
        stack.pop_back();

        TreeNode* node = frame.node;
        if (node == nullptr) continue;

        // Печать текущего узла с его отступом, типом ветви, словом и частотой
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
            // Формирование отступа для следующего уровня: сохраняем вертикальную черту, если есть левый брат
            std::string new_padding = frame.padding + (frame.has_left_sibling ? "|    " : "     ");
            // Сначала помещаем левого потомка, затем правого (LIFO обеспечит вывод правого выше левого)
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

    // Получение базовых характеристик дерева для заголовка визуализации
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

    // Отображение корня и запуск итеративной отрисовки всех его поддеревьев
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

// Отображение сводной статистики по словарю и характеристикам дерева поиска
void Show_Dictionary_Statistics(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Сначала загрузите данные.\n");
        return;
    }

    // Сбор количественных показателей словаря и структурных характеристик БДП
    int unique_words = Get_Unique_Words_Count(root);
    int total_words = Get_Total_Words_Count(root);
    int height = Get_Tree_Height(root);

    // Поиск максимальной и минимальной частот встречаемости слов
    int max_freq = 0;
    Find_Max_Frequency(root, max_freq);

    int min_freq = (root != nullptr) ? root->count : 0;
    Find_Min_Frequency(root, min_freq);

    // Теоретическая минимальная высота идеально сбалансированного бинарного дерева: ceil(log2(N + 1))
    int min_possible_height = (int)std::ceil(std::log2(unique_words + 1));
    // Отношение фактической высоты к идеальной (оценка качества балансировки дерева)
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

// Проверка, сохранен ли файл в кодировке UTF-8 с кириллицей (или с маркером UTF-8 BOM)
static bool Looks_Like_UTF8_Text(const std::string& text) {
    // Проверка наличия стандартной сигнатуры UTF-8 BOM (EF BB BF) в начале файла
    if (text.size() >= 3 &&
        (unsigned char)text[0] == 0xEF &&
        (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF) {
        return true;
    }

    bool has_utf8_cyrillic = false; // Флаг обнаружения хотя бы одного кириллического символа в UTF-8
    // Побайтовая валидация многобайтовых последовательностей UTF-8 по всему содержимому
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c < 0x80) continue; // Однобайтовый ASCII-символ

        // Двухбайтовая кириллица в UTF-8: ведущий байт 0xD0 или 0xD1 + байт продолжения 0x80..0xBF
        if ((c == 0xD0 || c == 0xD1) && i + 1 < text.size()) {
            unsigned char next = (unsigned char)text[i + 1];
            if (next >= 0x80 && next <= 0xBF) {
                has_utf8_cyrillic = true;
                ++i;
                continue;
            }
        }
        // Прочие допустимые 2-байтовые последовательности UTF-8 (110xxxxx 10xxxxxx)
        if ((c & 0xE0) == 0xC0 && i + 1 < text.size() && ((unsigned char)text[i + 1] & 0xC0) == 0x80) {
            ++i;
            continue;
        }
        // Допустимые 3-байтовые последовательности UTF-8 (1110xxxx 10xxxxxx 10xxxxxx)
        if ((c & 0xF0) == 0xE0 && i + 2 < text.size() &&
            ((unsigned char)text[i + 1] & 0xC0) == 0x80 && ((unsigned char)text[i + 2] & 0xC0) == 0x80) {
            i += 2;
            continue;
        }
        // Допустимые 4-байтовые последовательности UTF-8 (11110xxx 10xxxxxx 10xxxxxx 10xxxxxx)
        if ((c & 0xF8) == 0xF0 && i + 3 < text.size() &&
            ((unsigned char)text[i + 1] & 0xC0) == 0x80 &&
            ((unsigned char)text[i + 2] & 0xC0) == 0x80 &&
            ((unsigned char)text[i + 3] & 0xC0) == 0x80) {
            i += 3;
            continue;
        }
        // Обнаружен байт, не соответствующий синтаксису UTF-8 -> файл, скорее всего, в CP1251
        return false;
    }
    return has_utf8_cyrillic;
}

// Загрузка текстовых данных из файла и построение нового частотного словаря
void Load_Data_File(TreeNode*& root) {
    // Предупреждение о возможной потере текущего словаря перед загрузкой нового
    if (root != nullptr) {
        printf("Внимание! Загрузка новых данных удалит текущую структуру словаря.\n");
        if (safe_input_int(0, 1, "Вы действительно хотите продолжить? (1 - Да, 0 - Нет): ") != 1) {
            return;
        }
        printf("\n");
    }

    printf("Поиск доступных текстовых файлов (*.txt)...\n");

    // Сканирование стандартных каталогов расположения исходных текстов: '.', data/, tests/
    std::vector<std::filesystem::path> search_dirs = { ".", "data", "tests", "../data", "../tests" };
    std::vector<std::filesystem::path> txt_files;

    for (const auto& dir : search_dirs) {
        std::error_code ec;
        // Проверяем существование директории без выброса исключений через std::error_code
        if (std::filesystem::exists(dir, ec) && !ec && std::filesystem::is_directory(dir, ec) && !ec) {
            std::filesystem::directory_iterator it(dir, std::filesystem::directory_options::skip_permission_denied, ec);
            std::filesystem::directory_iterator end;
            for (; it != end && !ec; it.increment(ec)) {
                const auto& entry = *it;
                std::error_code file_ec;
                // Обрабатываем только обычные файлы (пропускаем подпапки и недоступные объекты)
                if (!entry.is_regular_file(file_ec) || file_ec) {
                    continue;
                }

                // Регистронезависимая проверка расширения .txt
                std::wstring ext = entry.path().extension().wstring();
                for (wchar_t& ch : ext) {
                    if (ch >= L'A' && ch <= L'Z') {
                        ch = (wchar_t)(ch + (L'a' - L'A'));
                    }
                }
                if (ext != L".txt") {
                    continue;
                }

                // Приведение имени файла к нижнему регистру для фильтрации выходных отчетов
                std::wstring wname = entry.path().filename().wstring();
                for (wchar_t& ch : wname) {
                    if (ch >= L'A' && ch <= L'Z') {
                        ch = (wchar_t)(ch + (L'a' - L'A'));
                    }
                }
                // Пропуск выходных сохраненных словарей, созданных самой программой
                if (wname.starts_with(L"frequency_dict") || wname.starts_with(L"dictionary")) {
                    continue;
                }

                std::filesystem::path norm_path = entry.path().lexically_normal();
                // Исключение дубликатов (в том числе при совпадении "." и "../data")
                bool duplicate = false;
                for (const auto& existing : txt_files) {
                    std::error_code eq_ec;
                    if (existing == norm_path || (std::filesystem::equivalent(existing, norm_path, eq_ec) && !eq_ec)) {
                        duplicate = true;
                        break;
                    }
                }
                if (!duplicate) {
                    txt_files.push_back(norm_path);
                }
            }
        }
    }

    // Проверка наличия хотя бы одного подходящего входного файла
    if (txt_files.empty()) {
        printf("[-] В доступных каталогах не найдено текстовых файлов (*.txt).\n");
        printf("    Поместите текстовый файл в папку data/ или tests/.\n");
        return;
    }

    // Вывод нумерованного списка найденных текстовых файлов
    printf("\nДоступные файлы для загрузки:\n");
    for (size_t i = 0; i < txt_files.size(); ++i) {
        std::string display_path = Path_To_CP1251(txt_files[i]);
        printf("\t%zu. %s\n", i + 1, display_path.c_str());
    }
    printf("\t0. Отмена\n");

    // Запрос выбора файла у пользователя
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

    // Считывание всего содержимого файла в строковый буфер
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

    // Предупреждение пользователя при обнаружении файла в кодировке UTF-8 вместо CP1251
    if (Looks_Like_UTF8_Text(text_content)) {
        printf("\n[!] Предупреждение: файл \"%s\", вероятно, сохранен в кодировке UTF-8.\n", display_path.c_str());
        printf("    Для корректного анализа кириллицы пересохраните файл в Windows-1251 (CP1251).\n");
    }

    // Построение нового дерева во временной структуре, чтобы не потерять текущий словарь при тексте без слов
    TreeNode* new_root = nullptr;
    int total_words = 0;
    int unique_words = 0;
    Parse_Text_To_Tree(text_content, new_root, total_words, unique_words);

    // Если в файле не нашлось ни одного слова, отменяем замену и освобождаем временный корень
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

    // Обновление глобального состояния приложения (данные только что загружены с диска)
    g_loaded_filename = display_path;
    g_is_modified = false;

    printf("\n[OK] Текст успешно загружен из файла \"%s\"!\n", display_path.c_str());
    printf("     Прочитано слов: %d\n", total_words);
    printf("     Сформировано узлов БДП (уникальных слов): %d\n", unique_words);
    printf("     Высота сформированного дерева: %d\n", Get_Tree_Height(root));
}

// Загрузка текстовых данных из консоли (ручной ввод с клавиатуры)
void Load_Data_Keyboard(TreeNode*& root) {
    // Предупреждение о перезаписи текущего словаря, если он не пуст
    if (root != nullptr) {
        printf("Внимание! Ввод новых данных удалит текущую структуру словаря.\n");
        if (safe_input_int(0, 1, "Вы действительно хотите продолжить? (1 - Да, 0 - Нет): ") != 1) {
            return;
        }
        printf("\n");
    }

    printf("Введите строку текста для частотного анализа:\n");
    printf("(Например: Программа формирует частотный словарь. Анализ словаря выполняется по дереву.)\n");
    printf("Ввод (Enter на пустой строке - отмена): ");

    // Считывание строки произвольного текста (с поддержкой пробелов и кириллицы)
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

    // Проверка, что во введенной строке выделено хотя бы одно слово
    if (new_root == nullptr || total_words == 0) {
        Clear_Tree(new_root);
        if (root != nullptr) {
            printf("\n[-] Во введенном тексте не найдено ни одного слова. Текущий словарь сохранен без изменений.\n");
        } else {
            printf("\n[-] Во введенном тексте не найдено ни одного слова.\n");
        }
        return;
    }

    // Замена старого дерева новым и отметка о наличии несохраненных данных
    Clear_Tree(root);
    root = new_root;

    g_loaded_filename = "[Ввод с клавиатуры]";
    g_is_modified = true;

    printf("\n[OK] Данные успешно обработаны!\n");
    printf("     Прочитано слов: %d | Уникальных слов: %d\n", total_words, unique_words);
}

// ====================================
// Функции сохранения словаря в файл
// ====================================

// Итеративный обход дерева для сохранения форматированной таблицы в поток файла
static bool Save_Formatted_Table(TreeNode* root, std::ofstream& out_file, int& counter, int total_words) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        counter++;
        // Вычисление относительной доли слова в процентах и форматирование в фиксированную ширину
        double pct = (total_words > 0) ? (100.0 * node->count / total_words) : 0.0;
        char pct_buf[32];
        snprintf(pct_buf, sizeof(pct_buf), "%-8.2f%%", pct);
        out_file << "| " << std::left << std::setw(5) << counter
                 << " | " << std::setw(32) << node->word
                 << " | " << std::setw(12) << node->count
                 << " | " << pct_buf << " |\n";
        // Возврат состояния потока позволяет прервать обход при ошибке записи на диск
        return static_cast<bool>(out_file);
    });
}

// Итеративный обход для сохранения простого списка пар (слово: частота)
static bool Save_Word_Count_List(TreeNode* root, std::ofstream& out_file) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        out_file << node->word << ": " << node->count << '\n';
        return static_cast<bool>(out_file);
    });
}

// Итеративный обход для сохранения в формате CSV (слово,частота) с экранированием кавычек по RFC 4180
static bool Save_CSV(TreeNode* root, std::ofstream& out_file) {
    return Traverse_InOrder_Iterative(root, [&](TreeNode* node) -> bool {
        out_file << '"';
        // Удваиваем внутренние двойные кавычки, если они встретятся в тексте ключа
        for (char c : node->word) {
            if (c == '"') {
                out_file << "\"\"";
            } else {
                out_file << c;
            }
        }
        out_file << "\"," << node->count << '\n';
        return static_cast<bool>(out_file);
    });
}

// ====================================
// Функции работы с метками времени
// ====================================

// Потокобезопасное форматирование временной метки std::time_t в строковое представление
static std::string Format_Timestamp(std::time_t t, bool for_filename) {
    // Защита вызова std::localtime мьютексом, так как она использует общий статический буфер
    static std::mutex time_mutex;
    std::lock_guard<std::mutex> lock(time_mutex);
    std::tm* tm_now = std::localtime(&t);
    char buf[64];
    if (tm_now != nullptr) {
        // Выбор шаблона: без двоеточий для имен файлов либо стандартный вид для отчетов
        const char* fmt = for_filename ? "%Y-%m-%d_%H-%M-%S" : "%Y-%m-%d %H:%M:%S";
        std::strftime(buf, sizeof(buf), fmt, tm_now);
    } else {
        // Запасное значение на случай сбоя преобразования системного времени
        if (for_filename) {
            snprintf(buf, sizeof(buf), "unknown_time");
        } else {
            snprintf(buf, sizeof(buf), "N/A");
        }
    }
    return std::string(buf);
}

// Получение текущей даты и времени:
// for_filename = true: "ГГГГ-ММ-ДД_ЧЧ-ММ-СС" (безопасно для имен файлов)
// for_filename = false: "ГГГГ-ММ-ДД ЧЧ:ММ:СС" (читаемый формат для отчетов)
std::string Get_Current_Timestamp(bool for_filename) {
    return Format_Timestamp(std::time(nullptr), for_filename);
}

// Обертка для получения метки времени в формате имени файла
std::string Get_Current_Timestamp_For_Filename() {
    return Get_Current_Timestamp(true);
}

// Обертка для получения метки времени в читаемом формате для вывода пользователю
std::string Get_Current_Timestamp_Display() {
    return Get_Current_Timestamp(false);
}

// Программное сохранение частотного словаря в файл (возвращает true при успешной записи)
// Поддерживает 3 формата: 1 - табличный отчет, 2 - список "слово: частота", 3 - CSV.
bool Save_Dictionary_To_File(TreeNode* root, int format_choice, const std::string& custom_filename, std::string* out_saved_filename, const std::string& output_dir) {
    // Базовая валидация входных параметров
    if (root == nullptr) return false;
    if (format_choice < 1 || format_choice > 3) return false;

    // Блокировка мьютекса гарантирует отсутствие гонки при генерации уникального имени файла
    std::lock_guard<std::mutex> export_lock(g_export_mutex);

    // Фиксация единого момента времени для имени файла и шапки отчета
    std::time_t now = std::time(nullptr);
    std::string ts_file = Format_Timestamp(now, true);
    std::string ts_display = Format_Timestamp(now, false);

    std::string filename_to_use = custom_filename;
    std::filesystem::path target_path;
    bool created_new_auto_file = false; // Флаг автогенерации: позволяет удалить недописанный файл при ошибке

    if (filename_to_use.empty()) {
        // Подготовка каталога экспорта (создается автоматически при отсутствии)
        std::string dir_str = output_dir.empty() ? "output" : output_dir;
        std::filesystem::path export_dir = CP1251_To_Path(dir_str);
        std::error_code ec;
        std::filesystem::create_directories(export_dir, ec);
        if (!std::filesystem::is_directory(export_dir, ec) || ec) {
            return false;
        }

        // Выбор префикса и расширения файла в зависимости от выбранного формата
        std::string prefix = "";
        std::string ext = "";
        if (format_choice == 1) {
            prefix = "frequency_dict_report_";
            ext = ".txt";
        } else if (format_choice == 2) {
            prefix = "frequency_dict_list_";
            ext = ".txt";
        } else if (format_choice == 3) {
            prefix = "frequency_dict_";
            ext = ".csv";
        }

        // При повторном сохранении в ту же секунду подбираем уникальный суффикс (_1, _2, ...),
        // чтобы не перезаписывать ранее созданный файл
        bool found_slot = false;
        const int max_collision_attempts = 100000;
        for (int attempt = 0; attempt <= max_collision_attempts; ++attempt) {
            std::string candidate_name = (attempt == 0)
                ? (prefix + ts_file + ext)
                : (prefix + ts_file + "_" + std::to_string(attempt) + ext);
            std::filesystem::path candidate_path = export_dir / candidate_name;

            std::error_code exists_ec;
            bool exists = std::filesystem::exists(candidate_path, exists_ec);
            if (exists_ec) {
                return false;
            }
            if (!exists) {
                target_path = candidate_path;
                filename_to_use = Path_To_Generic_CP1251(target_path);
                found_slot = true;
                created_new_auto_file = true;
                break;
            }
        }
        if (!found_slot) {
            return false;
        }
    } else {
        // Пользовательский путь: создаем родительские директории, если они указаны и не существуют
        target_path = CP1251_To_Path(filename_to_use);
        if (target_path.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(target_path.parent_path(), ec);
        }
    }

    // Стандартный std::ofstream(std::filesystem::path) нативно поддерживает пути с кириллицей
    std::ofstream out_file(target_path, std::ios::out | std::ios::trunc);
    if (!out_file.is_open()) {
        return false;
    }

    // Подсчет метаданных словаря и подготовка флага успешности записи
    int unique_words = Get_Unique_Words_Count(root);
    int total_words = Get_Total_Words_Count(root);
    int counter = 0;
    bool write_ok = true;

    // Запись содержимого файла в соответствии с выбранным форматом экспорта
    if (format_choice == 1) {
        // Формат 1: полный отчет с заголовком, метаданными и псевдографической таблицей
        out_file << "===============================================================================\n"
                 << "           ЧАСТОТНЫЙ СЛОВАРЬ ТЕКСТА (БИНАРНОЕ ДЕРЕВО ПОИСКА)                  \n"
                 << "===============================================================================\n"
                 << "Дата и время сохранения:                 " << ts_display << "\n";
        if (!g_loaded_filename.empty()) {
            out_file << "Источник данных:                         " << g_loaded_filename << "\n";
        }
        out_file << "Всего словоупотреблений в тексте:        " << total_words << "\n"
                 << "Количество уникальных слов:              " << unique_words << "\n"
                 << "Высота бинарного дерева поиска:          " << Get_Tree_Height(root) << "\n"
                 << "-------------------------------------------------------------------------------\n"
                 << "+-------+----------------------------------+--------------+-----------+\n"
                 << "|   №   | Слово                            | Частота      | Доля      |\n"
                 << "+-------+----------------------------------+--------------+-----------+\n";

        if (!out_file || !Save_Formatted_Table(root, out_file, counter, total_words)) {
            write_ok = false;
        }

        if (write_ok) {
            out_file << "+-------+----------------------------------+--------------+-----------+\n"
                     << "Всего записей в словаре: " << counter << ".\n";
            if (!out_file) {
                write_ok = false;
            }
        }
    } else if (format_choice == 2) {
        // Формат 2: компактный список пар "слово: частота"
        if (!Save_Word_Count_List(root, out_file)) {
            write_ok = false;
        }
    } else if (format_choice == 3) {
        // Формат 3: таблица CSV с заголовочной строкой
        out_file << "Word,Frequency\n";
        if (!out_file || !Save_CSV(root, out_file)) {
            write_ok = false;
        }
    }

    // Принудительный сброс буфера и проверка ошибок при закрытии файла
    out_file.flush();
    if (!out_file) {
        write_ok = false;
    }
    out_file.close();
    if (out_file.fail()) {
        write_ok = false;
    }

    // При ошибке записи удаляем частично сформированный автосозданный файл, чтобы не оставлять мусор
    if (!write_ok) {
        if (created_new_auto_file) {
            std::error_code remove_ec;
            std::filesystem::remove(target_path, remove_ec);
        }
        return false;
    }

    // Сброс флага несохраненных изменений и передача итогового пути вызывающей стороне
    g_is_modified = false;

    if (out_saved_filename) {
        *out_saved_filename = filename_to_use;
    }

    return true;
}

// Интерактивное сохранение частотного словаря в файл (с выбором формата вывода)
void Save_Data_File(TreeNode* root) {
    if (root == nullptr) {
        printf("Частотный словарь пуст. Нечего сохранять.\n");
        return;
    }

    // Подготовка меток времени для отображения предпросмотра имен будущих файлов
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

    // Запрос формата экспорта у пользователя
    printf("\n");
    int format_choice = safe_input_int(0, 3, "Ваш выбор: ");
    if (format_choice == 0 || format_choice == -1) {
        printf("Сохранение отменено.\n");
        return;
    }

    // Выполнение экспорта словаря на диск
    std::string saved_filename = "";
    if (!Save_Dictionary_To_File(root, format_choice, "", &saved_filename, export_dir)) {
        printf("Ошибка сохранения словаря в папку \"%s\"!\n", export_dir.c_str());
        return;
    }

    int unique_words = Get_Unique_Words_Count(root);
    printf("\n[OK] Словарь успешно сохранен в файл: \"%s\"!\n", saved_filename.c_str());
    printf("     Записано уникальных слов: %d\n", unique_words);
}

// ============================================================================
// Главное меню приложения
// ============================================================================

// Основной интерактивный цикл программы: отображает состояние словаря,
// обрабатывает выбор пользователя и гарантирует освобождение памяти при выходе.
void Main_Menu() {
    TreeNode* root = nullptr; // Указатель на корень текущего бинарного дерева поиска
    int choice = -1;          // Выбранный пользователем пункт меню

    do {
        system("cls");
        printf("===============================================================================\n");
        printf("  ПРОГРАММА ФОРМИРОВАНИЯ И АНАЛИЗА ЧАСТОТНОГО СЛОВАРЯ ТЕКСТА НА ОСНОВЕ БДП    \n");
        printf("===============================================================================\n");

        // Индикация наличия несохраненных данных (например, после ручного ввода с клавиатуры)
        if (g_is_modified) {
            printf(" [!] Внимание: присутствуют несохраненные изменения в словаре!\n");
        }
        // Отображение краткой сводки о текущем состоянии словаря в памяти
        if (root != nullptr) {
            printf(" Текущее состояние: словарь активен (узлов: %d, слов: %d)\n",
                   Get_Unique_Words_Count(root), Get_Total_Words_Count(root));
        } else {
            printf(" Текущее состояние: словарь пуст\n");
        }
        printf("-------------------------------------------------------------------------------\n");

        // Вывод списка доступных операций меню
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

        // Безопасный ввод номера пункта меню (0..9)
        choice = safe_input_int(0, 9, "Ваш выбор: ");

        // Обработка аварийного завершения потока ввода (EOF / Ctrl+Z): освобождаем память и выходим
        if (choice == -1) {
            Clear_Tree(root);
            break;
        }

        // Обработка выхода из программы с проверкой несохраненных изменений
        if (choice == 0) {
            if (g_is_modified) {
                printf("\nУ вас есть несохраненные изменения в словаре!\n");
                if (safe_input_int(0, 1, "Вы уверены, что хотите выйти без сохранения? (1 - Да, 0 - Нет): ") == 0) {
                    continue; // Пользователь передумал выходить — возврат в главное меню
                }
            }
            Clear_Tree(root); // Полная очистка динамической памяти дерева перед завершением
            printf("\nОсвобождение памяти завершено. Завершение работы программы...\n");
            break;
        }

        // Очистка консоли перед выполнением выбранной операции
        system("cls");

        // Диспетчеризация выбранного пункта меню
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

        // Ожидание нажатия Enter, чтобы пользователь успел ознакомиться с результатом операции
        Pause_And_Return();

    } while (true);
}
