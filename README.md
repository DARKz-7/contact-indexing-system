# Contact Indexing System

A command-line phone book in **C++17** that uses a **Trie** to search contacts by name or number prefix. Data is saved locally in a text file.

## Features

- **Prefix search** by name (case-insensitive) or phone number
- **Lookup by alphanumeric ID**
- **Add, update, delete and list** contacts (listing is alphabetical)
- **Duplicate protection** for IDs and phone numbers
- **Input validation** and number clean-up (spaces, dashes, leading `+91`)
- **Persistent storage** in `contacts.txt`, written through a temporary file

## Build and run

```bash
g++ -std=c++17 -Wall -Wextra -o contact_index contact_index.cpp
./contact_index        # Windows: contact_index.exe
```

## Design

| Component | Role |
|---|---|
| `Trie` | Prefix index from a key to contact IDs; prunes unused nodes on delete |
| `Contact` | ID, name, number |
| `PhoneBook` | Validation, storage, both indexes, file I/O |
| CLI functions | Menu, prompts, table output |

Contacts are stored once in a `std::map` keyed by ID. The name and number Tries hold only IDs. Child nodes are owned by `std::unique_ptr`, so there is no manual `delete`.

## Complexity

`L` = key length, `V` = nodes under the matched prefix, `m` = matches, `n` = contacts.

| Operation | Cost |
|---|---|
| Trie insert / delete (path traversal) | O(L), as the alphabet is fixed |
| Prefix search | O(L + V + m log n) |
| Lookup by ID | O(log n) |
| Save to file | O(n) |

A linear scan checks all `n` contacts on every search. The Trie only visits the matching branch.

## File format

One contact per line: `id|name|number`

## Limitations

- Name search matches from the start of the full name, not from the surname
- English letters and digits only in names
- Each change rewrites the whole file
