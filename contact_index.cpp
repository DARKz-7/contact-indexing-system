// Contact Indexing System: a Trie-based phone book for the terminal (C++17).
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using std::string;

// ---------- Input normalisation and validation ----------

string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Index key for names and IDs: lower case, single spaces.
string toKey(const string& s) {
    string out;
    for (unsigned char c : trim(s)) {
        if (std::isspace(c)) {
            if (!out.empty() && out.back() != ' ') out += ' ';
        } else {
            out += static_cast<char>(std::tolower(c));
        }
    }
    return out;
}

bool isValidName(const string& s) {
    if (s.empty() || s.size() > 40) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isalnum(c) || c == ' ' || c == '.' || c == '\'' || c == '-';
    });
}

bool isValidId(const string& s) {
    if (s.empty() || s.size() > 15) return false;
    return std::all_of(s.begin(), s.end(),
                       [](unsigned char c) { return std::isalnum(c) != 0; });
}

// Drops spaces, dashes and a leading +91. Returns "" on any other character.
string cleanNumber(const string& raw) {
    string s = trim(raw);
    if (s.rfind("+91", 0) == 0) s = s.substr(3);
    string out;
    for (unsigned char c : s) {
        if (std::isdigit(c)) out += static_cast<char>(c);
        else if (c != ' ' && c != '-') return "";
    }
    return out;
}

bool isValidNumber(const string& digits) {
    return digits.size() >= 3 && digits.size() <= 15;
}

// ---------- Trie ----------

// Maps a string key to the IDs of all contacts stored under it.
// unique_ptr owns each child, so nodes are freed automatically.
class Trie {
    struct Node {
        std::map<char, std::unique_ptr<Node>> children;
        std::vector<string> ids;  // contacts whose key ends here
    };
    Node root;

    static void collect(const Node& node, std::vector<string>& out) {
        out.insert(out.end(), node.ids.begin(), node.ids.end());
        for (const auto& child : node.children) collect(*child.second, out);
    }

    // Returns true if the node is now empty and its parent can delete it.
    static bool erase(Node& node, const string& key, size_t depth, const string& id) {
        if (depth == key.size()) {
            node.ids.erase(std::remove(node.ids.begin(), node.ids.end(), id), node.ids.end());
        } else {
            auto it = node.children.find(key[depth]);
            if (it != node.children.end() && erase(*it->second, key, depth + 1, id))
                node.children.erase(it);
        }
        return node.ids.empty() && node.children.empty();
    }

public:
    void insert(const string& key, const string& id) {
        Node* cur = &root;
        for (char c : key) {
            auto& next = cur->children[c];
            if (!next) next = std::make_unique<Node>();
            cur = next.get();
        }
        cur->ids.push_back(id);
    }

    void remove(const string& key, const string& id) { erase(root, key, 0, id); }

    std::vector<string> withPrefix(const string& prefix) const {
        const Node* cur = &root;
        for (char c : prefix) {
            auto it = cur->children.find(c);
            if (it == cur->children.end()) return {};
            cur = it->second.get();
        }
        std::vector<string> out;
        collect(*cur, out);
        return out;
    }
};

// ---------- Phone book ----------

struct Contact {
    string id;
    string name;
    string number;
};

class PhoneBook {
    std::map<string, Contact> contacts;  // key: lower-case ID
    Trie nameIndex;
    Trie numberIndex;
    string path;

    std::vector<Contact> resolve(const std::vector<string>& keys) const {
        std::vector<Contact> out;
        for (const auto& k : keys) out.push_back(contacts.at(k));
        return out;
    }

    // Validates and indexes a contact without saving. Returns an error or "".
    string insert(const string& id, const string& name, const string& number) {
        Contact c{trim(id), trim(name), cleanNumber(number)};
        if (!isValidId(c.id)) return "ID must be 1-15 letters or digits.";
        if (!isValidName(c.name)) return "Name must be 1-40 characters: letters, digits, space . ' -";
        if (!isValidNumber(c.number)) return "Number must have 3-15 digits.";

        string key = toKey(c.id);
        if (contacts.count(key)) return "A contact with this ID already exists.";
        for (const auto& k : numberIndex.withPrefix(c.number))
            if (contacts.at(k).number == c.number)
                return "This number is already saved for " + contacts.at(k).name + ".";

        nameIndex.insert(toKey(c.name), key);
        numberIndex.insert(c.number, key);
        contacts[key] = c;
        return "";
    }

    void erase(const string& key) {
        const Contact& c = contacts.at(key);
        nameIndex.remove(toKey(c.name), key);
        numberIndex.remove(c.number, key);
        contacts.erase(key);
    }

public:
    explicit PhoneBook(string file) : path(std::move(file)) {}

    // Reads "id|name|number" lines. Returns the number of lines skipped.
    int load() {
        namespace fs = std::filesystem;
        if (!fs::exists(path)) return 0;  // first run
        std::ifstream in(path);
        if (!in) {
            std::cerr << "Cannot read " << path << ". Exiting so it is not overwritten.\n";
            std::exit(1);
        }
        int skipped = 0;
        string line;
        while (std::getline(in, line)) {
            if (trim(line).empty()) continue;
            std::istringstream row(line);
            string id, name, number;
            std::getline(row, id, '|');
            std::getline(row, name, '|');
            std::getline(row, number);
            if (!insert(id, name, number).empty()) ++skipped;
        }
        if (skipped > 0)  // keep the original before the next save drops bad lines
            fs::copy_file(path, path + ".bak", fs::copy_options::overwrite_existing);
        return skipped;
    }

    // Writes to a temporary file first, then swaps it in.
    bool save() const {
        const string tmp = path + ".tmp";
        std::ofstream out(tmp);
        for (const auto& entry : contacts) {
            const Contact& c = entry.second;
            out << c.id << '|' << c.name << '|' << c.number << '\n';
        }
        out.close();
        if (!out) return false;
        std::error_code ec;
        std::filesystem::rename(tmp, path, ec);
        return !ec;
    }

    string add(const string& id, const string& name, const string& number) {
        return insert(id, name, number);
    }

    bool remove(const string& id) {
        string key = toKey(id);
        if (!contacts.count(key)) return false;
        erase(key);
        return true;
    }

    // Empty name or number keeps the old value. Returns an error or "".
    string update(const string& id, const string& name, const string& number) {
        const Contact* found = findById(id);
        if (!found) return "No contact with that ID.";
        const Contact old = *found;
        erase(toKey(old.id));
        string error = insert(old.id, name.empty() ? old.name : name,
                              number.empty() ? old.number : number);
        if (!error.empty()) insert(old.id, old.name, old.number);  // roll back
        return error;
    }

    const Contact* findById(const string& id) const {
        auto it = contacts.find(toKey(id));
        return it == contacts.end() ? nullptr : &it->second;
    }

    std::vector<Contact> searchByName(const string& prefix) const {
        return resolve(nameIndex.withPrefix(toKey(prefix)));
    }

    std::vector<Contact> searchByNumber(const string& prefix) const {
        return resolve(numberIndex.withPrefix(prefix));
    }

    // All contacts, alphabetical by name (the empty prefix matches everything).
    std::vector<Contact> all() const { return searchByName(""); }

    size_t size() const { return contacts.size(); }
};

// ---------- Command-line interface ----------

string prompt(const string& label) {
    std::cout << label;
    string line;
    if (!std::getline(std::cin, line)) {
        std::cout << "\nGoodbye.\n";
        std::exit(0);  // every change is already saved
    }
    return trim(line);
}

void print(const std::vector<Contact>& list) {
    if (list.empty()) {
        std::cout << "No matching contacts.\n";
        return;
    }
    std::cout << '\n' << std::left << std::setw(17) << "ID" << std::setw(42) << "Name"
              << "Number\n" << string(74, '-') << '\n';
    for (const auto& c : list)
        std::cout << std::setw(17) << c.id << std::setw(42) << c.name << c.number << '\n';
    std::cout << list.size() << " contact(s).\n";
}

void saveAndReport(const PhoneBook& book, const string& success) {
    if (book.save()) std::cout << success << '\n';
    else std::cout << "Warning: change made, but the file could not be saved.\n";
}

int main() {
    PhoneBook book("contacts.txt");
    int skipped = book.load();
    std::cout << "Loaded " << book.size() << " contact(s).\n";
    if (skipped > 0)
        std::cout << "Skipped " << skipped << " bad line(s); original kept in contacts.txt.bak\n";

    while (true) {
        std::cout << "\n=== Contact Indexing System ===\n"
                     "1. Add contact\n2. Search by name\n3. Search by number\n"
                     "4. Find by ID\n5. Update contact\n6. Delete contact\n"
                     "7. List all\n0. Exit\n";
        string choice = prompt("Choice: ");

        if (choice == "1") {
            string id = prompt("ID: ");
            string name = prompt("Name: ");
            string number = prompt("Number: ");
            string error = book.add(id, name, number);
            if (error.empty()) saveAndReport(book, "Contact added.");
            else std::cout << error << '\n';
        } else if (choice == "2") {
            print(book.searchByName(prompt("Name starts with: ")));
        } else if (choice == "3") {
            string raw = prompt("Number starts with: ");
            string digits = cleanNumber(raw);
            if (digits.empty()) std::cout << "Enter at least one digit.\n";
            else print(book.searchByNumber(digits));
        } else if (choice == "4") {
            const Contact* c = book.findById(prompt("ID: "));
            print(c ? std::vector<Contact>{*c} : std::vector<Contact>{});
        } else if (choice == "5") {
            string id = prompt("ID to update: ");
            if (!book.findById(id)) {
                std::cout << "No contact with that ID.\n";
                continue;
            }
            string name = prompt("New name (Enter to keep): ");
            string number = prompt("New number (Enter to keep): ");
            string error = book.update(id, name, number);
            if (error.empty()) saveAndReport(book, "Contact updated.");
            else std::cout << error << '\n';
        } else if (choice == "6") {
            if (book.remove(prompt("ID to delete: "))) saveAndReport(book, "Contact deleted.");
            else std::cout << "No contact with that ID.\n";
        } else if (choice == "7") {
            print(book.all());
        } else if (choice == "0") {
            std::cout << "Goodbye.\n";
            return 0;
        } else {
            std::cout << "Invalid choice. Enter 0-7.\n";
        }
    }
}
