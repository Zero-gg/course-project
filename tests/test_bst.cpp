#include "source.h"
#include <iostream>
#include <cassert>
#include <vector>
#include <fstream>
#include <filesystem>

void Test_Tree_Insertion_And_Search() {
    std::cout << "[RUN] Testing Tree Insertion and Search..." << std::endl;
    TreeNode* root = nullptr;

    Insert_Word(root, "яблоко");
    Insert_Word(root, "апельсин");
    Insert_Word(root, "банан");
    Insert_Word(root, "яблоко");
    Insert_Word(root, "банан");
    Insert_Word(root, "яблоко");

    assert(root != nullptr);
    assert(Get_Unique_Words_Count(root) == 3);
    assert(Get_Total_Words_Count(root) == 6);

    TreeNode* found_apple = Search_Word(root, "яблоко");
    assert(found_apple != nullptr);
    assert(found_apple->count == 3);

    TreeNode* found_banana = Search_Word(root, "банан");
    assert(found_banana != nullptr);
    assert(found_banana->count == 2);

    TreeNode* found_orange = Search_Word(root, "апельсин");
    assert(found_orange != nullptr);
    assert(found_orange->count == 1);

    TreeNode* not_found = Search_Word(root, "груша");
    assert(not_found == nullptr);

    Clear_Tree(root);
    assert(root == nullptr);
    std::cout << "[PASS] Tree Insertion and Search passed!" << std::endl;
}

void Test_Text_Parsing_And_Normalization() {
    std::cout << "[RUN] Testing Text Parsing and Normalization..." << std::endl;
    TreeNode* root = nullptr;

    std::string text = "Привет, мир! Привет, мир... ПРИВЕТ всем: мир прекрасен! Какой-то тест, во-первых тест!";
    int total_words = 0;
    int unique_words = 0;

    Parse_Text_To_Tree(text, root, total_words, unique_words);

    TreeNode* privet = Search_Word(root, "привет");
    assert(privet != nullptr);
    assert(privet->count == 3);

    TreeNode* mir = Search_Word(root, "мир");
    assert(mir != nullptr);
    assert(mir->count == 3);

    TreeNode* hyphen_word1 = Search_Word(root, "какой-то");
    assert(hyphen_word1 != nullptr);
    assert(hyphen_word1->count == 1);

    TreeNode* hyphen_word2 = Search_Word(root, "во-первых");
    assert(hyphen_word2 != nullptr);
    assert(hyphen_word2->count == 1);

    TreeNode* test_node = Search_Word(root, "тест");
    assert(test_node != nullptr);
    assert(test_node->count == 2);

    Clear_Tree(root);
    assert(root == nullptr);
    std::cout << "[PASS] Text Parsing and Normalization passed!" << std::endl;
}

void Test_Multilingual_Alphabetical_Order() {
    std::cout << "[RUN] Testing Alphabetical Order (Russian and English)..." << std::endl;
    assert(Compare_Words("apple", "banana") < 0);
    assert(Compare_Words("banana", "apple") > 0);
    assert(Compare_Words("apple", "apple") == 0);

    // Latin comes before Cyrillic
    assert(Compare_Words("zoo", "арбуз") < 0);

    // Cyrillic alphabetical order
    assert(Compare_Words("арбуз", "банан") < 0);
    assert(Compare_Words("енот", "ёж") < 0);
    assert(Compare_Words("ёж", "жираф") < 0);
    assert(Compare_Words("жираф", "яблоко") < 0);

    std::cout << "[PASS] Alphabetical Order passed!" << std::endl;
}

void Test_Tree_Height_And_Metrics() {
    std::cout << "[RUN] Testing Tree Height and Metrics..." << std::endl;
    TreeNode* root = nullptr;

    assert(Get_Tree_Height(root) == 0);
    assert(Get_Unique_Words_Count(root) == 0);

    Insert_Word(root, "m");
    assert(Get_Tree_Height(root) == 1);

    Insert_Word(root, "c");
    assert(Get_Tree_Height(root) == 2);

    Insert_Word(root, "t");
    assert(Get_Tree_Height(root) == 2);

    Insert_Word(root, "a");
    assert(Get_Tree_Height(root) == 3);

    Clear_Tree(root);
    assert(root == nullptr);
    assert(Get_Tree_Height(root) == 0);
    std::cout << "[PASS] Tree Height and Metrics passed!" << std::endl;
}

void Test_Dataset_Loading() {
    std::cout << "[RUN] Testing Loading dataset.txt..." << std::endl;
    TreeNode* root = nullptr;

    std::ifstream in("data/dataset.txt", std::ios::binary);
    assert(in.is_open());
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();

    int total_words = 0;
    int unique_words = 0;
    Parse_Text_To_Tree(content, root, total_words, unique_words);

    assert(total_words > 0);
    assert(unique_words > 0);
    assert(root != nullptr);

    TreeNode* derevo = Search_Word(root, "дерева");
    assert(derevo != nullptr);

    TreeNode* bst = Search_Word(root, "поиска");
    assert(bst != nullptr);

    Clear_Tree(root);
    assert(root == nullptr);
    std::cout << "[PASS] Dataset Loading passed!" << std::endl;
}

void Test_Show_Tree_Structure() {
    std::cout << "[RUN] Testing Show_Tree_Structure (Greenberg Pseudographics)..." << std::endl;
    // 1. Empty tree test
    Show_Tree_Structure(nullptr);

    // 2. Tree with multiple nodes
    TreeNode* root = nullptr;
    std::vector<std::string> words = {"orange", "banana", "peach", "apple", "lemon", "zebra"};
    for (const auto& w : words) {
        Insert_Word(root, w);
    }
    assert(root != nullptr);
    Show_Tree_Structure(root);
    Clear_Tree(root);
    assert(root == nullptr);
    std::cout << "[PASS] Show_Tree_Structure passed!" << std::endl;
}
void Test_Timestamp_And_Save_Dictionary() {
    std::cout << "[RUN] Testing Timestamp Generation and File Saving..." << std::endl;
    std::string ts_file = Get_Current_Timestamp_For_Filename();
    std::string ts_disp = Get_Current_Timestamp_Display();

    // Проверка формата меток времени
    assert(!ts_file.empty());
    assert(!ts_disp.empty());
    assert(ts_file.find(':') == std::string::npos);
    assert(ts_file.find('/') == std::string::npos);
    assert(ts_file.find('\\') == std::string::npos);
    assert(ts_file.find(' ') == std::string::npos);
    assert(ts_disp.find(':') != std::string::npos);
    assert(ts_disp.find(' ') != std::string::npos);

    // Подготовка тестового дерева
    TreeNode* root = nullptr;
    Insert_Word(root, "алгоритм");
    Insert_Word(root, "структура");
    Insert_Word(root, "алгоритм");

    // 1. Проверка сохранения отчета с метаданными и временной меткой в папку экспорта
    std::string saved_report;
    bool ok_rep = Save_Dictionary_To_File(root, 1, "", &saved_report);
    assert(ok_rep);
    assert(!saved_report.empty());
    assert(saved_report.find("output/frequency_dict_report_") != std::string::npos ||
           saved_report.find("output\\frequency_dict_report_") != std::string::npos);
    assert(saved_report.ends_with(".txt"));
    assert(std::filesystem::exists(saved_report));

    std::ifstream in_rep(saved_report);
    assert(in_rep.is_open());
    std::string rep_content((std::istreambuf_iterator<char>(in_rep)), std::istreambuf_iterator<char>());
    in_rep.close();
    assert(rep_content.find("Дата и время сохранения:") != std::string::npos);
    assert(rep_content.find("алгоритм") != std::string::npos);
    std::filesystem::remove(saved_report);

    // 2. Проверка сохранения простого списка в папку экспорта
    std::string saved_list;
    bool ok_list = Save_Dictionary_To_File(root, 2, "", &saved_list);
    assert(ok_list);
    assert(saved_list.find("output/frequency_dict_list_") != std::string::npos ||
           saved_list.find("output\\frequency_dict_list_") != std::string::npos);
    assert(saved_list.ends_with(".txt"));
    assert(std::filesystem::exists(saved_list));
    std::filesystem::remove(saved_list);

    // 3. Проверка сохранения CSV в папку экспорта
    std::string saved_csv;
    bool ok_csv = Save_Dictionary_To_File(root, 3, "", &saved_csv);
    assert(ok_csv);
    assert(saved_csv.find("output/frequency_dict_") != std::string::npos ||
           saved_csv.find("output\\frequency_dict_") != std::string::npos);
    assert(saved_csv.ends_with(".csv"));
    assert(std::filesystem::exists(saved_csv));
    std::filesystem::remove(saved_csv);

    Clear_Tree(root);
    assert(root == nullptr);
    std::cout << "[PASS] Timestamp Generation and File Saving passed!" << std::endl;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "     RUNNING BST DICTIONARY TESTS       " << std::endl;
    std::cout << "========================================" << std::endl;

    Test_Multilingual_Alphabetical_Order();
    Test_Tree_Insertion_And_Search();
    Test_Text_Parsing_And_Normalization();
    Test_Tree_Height_And_Metrics();
    Test_Dataset_Loading();
    Test_Show_Tree_Structure();
    Test_Timestamp_And_Save_Dictionary();

    std::cout << "========================================" << std::endl;
    std::cout << "       ALL TESTS PASSED SUCCESSFULLY!   " << std::endl;
    std::cout << "========================================" << std::endl;
    return 0;
}
