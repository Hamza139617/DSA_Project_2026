#pragma once

#include "Tokenizer.h"
#include "Operation.h"
#include "DocText.h"

struct SearchPosting
{
    unsigned long long fileId;
    unsigned long long lineId;
};

inline bool postingBefore(const SearchPosting& a, const SearchPosting& b)
{
    return a.fileId < b.fileId || (a.fileId == b.fileId && a.lineId < b.lineId);
}

template <int Order>
class BPlusSearchIndex
{
    static_assert(Order >= 3, "B+ tree order must be at least three");

    struct Entry
    {
        std::string token;
        DynArray<SearchPosting> postings;

        explicit Entry(const std::string& value) : token(value) {}
    };

    struct Node
    {
        bool leaf;
        int count = 0;
        Node* parent = nullptr;
        Node* next = nullptr;
        Entry* entries[Order] = {};
        Node* children[Order + 1] = {};
        std::string minimum;
        std::string separators[Order - 1];

        explicit Node(bool isLeaf) : leaf(isLeaf) {}
    };

    struct PostingCursor
    {
        const DynArray<SearchPosting>* list;
        int position;
    };

    static bool cursorBefore(const PostingCursor& a, const PostingCursor& b)
    {
        return postingBefore(a.list->get(a.position), b.list->get(b.position));
    }

    Node* root = new Node(true);

    static int minimumCount(const Node* node)
    {
        return node->leaf ? Order / 2 : (Order + 1) / 2;
    }

    static int maximumCount(const Node* node)
    {
        return node->leaf ? Order - 1 : Order;
    }

    static void refresh(Node* node)
    {
        if (node->count == 0)
        {
            node->minimum.clear();
        }
        else if (node->leaf)
        {
            node->minimum = node->entries[0]->token;
        }
        else
        {
            node->minimum = node->children[0]->minimum;
            for (int i = 1; i < node->count; ++i)
            {
                node->separators[i - 1] = node->children[i]->minimum;
            }
        }
    }

    Node* leafFor(const std::string& token) const
    {
        Node* node = root;
        while (!node->leaf)
        {
            int child = 0;
            while (child + 1 < node->count && token >= node->separators[child])
            {
                ++child;
            }
            node = node->children[child];
        }
        return node;
    }

    Node* firstLeaf() const
    {
        Node* node = root;
        while (!node->leaf)
        {
            node = node->children[0];
        }
        return node;
    }

    static int entryPosition(const Node* leaf, const std::string& token)
    {
        int position = 0;
        while (position < leaf->count && leaf->entries[position]->token < token)
        {
            ++position;
        }
        return position;
    }

    static int childPosition(const Node* parent, const Node* child)
    {
        int position = 0;
        while (parent->children[position] != child)
        {
            ++position;
        }
        return position;
    }

    // Both leaves and internal nodes move one slot at a time.
    static void copySlot(Node* to, int at, Node* from, int index)
    {
        if (to->leaf)
        {
            to->entries[at] = from->entries[index];
        }
        else
        {
            to->children[at] = from->children[index];
            to->children[at]->parent = to;
        }
    }

    static void removeSlot(Node* node, int at)
    {
        --node->count;
        for (int i = at; i < node->count; ++i)
        {
            copySlot(node, i, node, i + 1);
        }
    }

    void split(Node* node)
    {
        Node* right = new Node(node->leaf);
        int leftCount = node->count / 2;
        for (int i = leftCount; i < node->count; ++i)
        {
            copySlot(right, right->count++, node, i);
        }
        node->count = leftCount;
        if (node->leaf)
        {
            right->next = node->next;
            node->next = right;
        }
        refresh(node);
        refresh(right);

        Node* parent = node->parent;
        if (parent == nullptr)
        {
            parent = new Node(false);
            parent->children[0] = node;
            parent->count = 1;
            node->parent = parent;
            root = parent;
        }

        int position = childPosition(parent, node) + 1;
        for (int i = parent->count; i > position; --i)
        {
            copySlot(parent, i, parent, i - 1);
        }
        parent->children[position] = right;
        right->parent = parent;
        ++parent->count;
    }

    void repairAfterInsert(Node* node)
    {
        while (node != nullptr)
        {
            if (node->count > maximumCount(node))
            {
                split(node);
            }
            else
            {
                refresh(node);
            }
            node = node->parent;
        }
    }

    static void mergeNodes(Node* left, Node* right)
    {
        for (int i = 0; i < right->count; ++i)
        {
            copySlot(left, left->count++, right, i);
        }
        if (left->leaf)
        {
            left->next = right->next;
        }
        Node* parent = right->parent;
        removeSlot(parent, childPosition(parent, right));
        delete right;
        refresh(left);
    }

    void repairAfterErase(Node* node)
    {
        while (node != root)
        {
            Node* parent = node->parent;
            if (node->count >= minimumCount(node))
            {
                refresh(node);
                node = parent;
                continue;
            }

            int at = childPosition(parent, node);
            Node* left = at > 0 ? parent->children[at - 1] : nullptr;
            Node* right = at + 1 < parent->count ? parent->children[at + 1] : nullptr;
            if (left != nullptr && left->count > minimumCount(left))
            {
                for (int i = node->count; i > 0; --i)
                {
                    copySlot(node, i, node, i - 1);
                }
                --left->count;
                copySlot(node, 0, left, left->count);
                ++node->count;
                refresh(left);
                refresh(node);
            }
            else if (right != nullptr && right->count > minimumCount(right))
            {
                copySlot(node, node->count++, right, 0);
                removeSlot(right, 0);
                refresh(right);
                refresh(node);
            }
            else if (left != nullptr)
            {
                mergeNodes(left, node);
            }
            else
            {
                mergeNodes(node, right);
            }
            node = parent;
        }

        if (!root->leaf && root->count == 1)
        {
            root = node->children[0];
            root->parent = nullptr;
            delete node;
        }
        refresh(root);
    }

    static int postingPosition(const DynArray<SearchPosting>& list, const SearchPosting& posting)
    {
        int low = 0;
        int high = list.getSize();
        while (low < high)
        {
            int middle = low + (high - low) / 2;
            if (postingBefore(list.get(middle), posting))
            {
                low = middle + 1;
            }
            else
            {
                high = middle;
            }
        }
        return low;
    }

    static void destroy(Node* node)
    {
        for (int i = 0; i < node->count; ++i)
        {
            if (node->leaf)
            {
                delete node->entries[i];
            }
            else
            {
                destroy(node->children[i]);
            }
        }
        delete node;
    }

    static bool checkNode(const Node* node, const Node* parent, int depth,
                          int& leafDepth, const Node*& previous)
    {
        int minimum = parent != nullptr ? minimumCount(node) : (node->leaf ? 0 : 2);
        if (node->parent != parent || node->count < minimum || node->count > maximumCount(node))
        {
            return false;
        }

        if (!node->leaf)
        {
            for (int i = 0; i < node->count; ++i)
            {
                const Node* child = node->children[i];
                if (child == nullptr ||
                    (i == 0 ? node->minimum : node->separators[i - 1]) != child->minimum ||
                    !checkNode(child, node, depth + 1, leafDepth, previous))
                {
                    return false;
                }
            }
            return true;
        }

        if (leafDepth == -1)
        {
            leafDepth = depth;
        }
        if (leafDepth != depth || (previous != nullptr && previous->next != node))
        {
            return false;
        }
        for (int i = 0; i < node->count; ++i)
        {
            const Entry* entry = node->entries[i];
            if (entry == nullptr || entry->postings.getSize() == 0)
            {
                return false;
            }
            if (i == 0 && (node->minimum != entry->token ||
                (previous != nullptr && previous->entries[previous->count - 1]->token >= entry->token)))
            {
                return false;
            }
            if (i > 0 && node->entries[i - 1]->token >= entry->token)
            {
                return false;
            }
            for (int j = 1; j < entry->postings.getSize(); ++j)
            {
                if (!postingBefore(entry->postings.get(j - 1), entry->postings.get(j)))
                {
                    return false;
                }
            }
        }
        previous = node;
        return true;
    }

    static void collectTokens(const std::string& text, HashMap<std::string, bool>& set)
    {
        DynArray<std::string> tokens = tokenize(text);
        for (int i = 0; i < tokens.getSize(); ++i)
        {
            set.insert(tokens.get(i), true);
        }
    }

public:
    BPlusSearchIndex() = default;
    BPlusSearchIndex(const BPlusSearchIndex&) = delete;
    BPlusSearchIndex& operator=(const BPlusSearchIndex&) = delete;

    ~BPlusSearchIndex()
    {
        destroy(root);
    }

    const DynArray<SearchPosting>* lookup(const std::string& token) const
    {
        const Node* leaf = leafFor(token);
        int at = entryPosition(leaf, token);
        if (at == leaf->count || leaf->entries[at]->token != token)
        {
            return nullptr;
        }
        return &leaf->entries[at]->postings;
    }

    void add(const std::string& token, SearchPosting posting)
    {
        Node* leaf = leafFor(token);
        int at = entryPosition(leaf, token);
        bool newEntry = at == leaf->count || leaf->entries[at]->token != token;
        if (newEntry)
        {
            Entry* entry = new Entry(token);
            for (int i = leaf->count; i > at; --i)
            {
                leaf->entries[i] = leaf->entries[i - 1];
            }
            leaf->entries[at] = entry;
            ++leaf->count;
        }

        DynArray<SearchPosting>& list = leaf->entries[at]->postings;
        int position = postingPosition(list, posting);
        if (position < list.getSize() && !postingBefore(posting, list.get(position)))
        {
            return;
        }
        list.push(posting);
        for (int i = list.getSize() - 1; i > position; --i)
        {
            list.get(i) = list.get(i - 1);
        }
        list.get(position) = posting;
        if (newEntry)
        {
            repairAfterInsert(leaf);
        }
    }

    void remove(const std::string& token, SearchPosting posting)
    {
        Node* leaf = leafFor(token);
        int at = entryPosition(leaf, token);
        if (at == leaf->count || leaf->entries[at]->token != token)
        {
            return;
        }
        DynArray<SearchPosting>& list = leaf->entries[at]->postings;
        int position = postingPosition(list, posting);
        if (position == list.getSize() || postingBefore(posting, list.get(position)))
        {
            return;
        }
        list.removeAt(position);
        if (list.getSize() == 0)
        {
            delete leaf->entries[at];
            removeSlot(leaf, at);
            repairAfterErase(leaf);
        }
    }

    DynArray<SearchPosting> prefix(const std::string& value) const
    {
        DynArray<const DynArray<SearchPosting>*> lists;
        const Node* leaf = leafFor(value);
        int at = entryPosition(leaf, value);
        bool done = false;
        while (leaf != nullptr && !done)
        {
            for (int i = at; i < leaf->count; ++i)
            {
                const Entry* entry = leaf->entries[i];
                if (entry->token.compare(0, value.size(), value) != 0)
                {
                    done = true;
                    break;
                }
                lists.push(&entry->postings);
            }
            leaf = leaf->next;
            at = 0;
        }

        MinHeap<PostingCursor> pending(lists.getSize(), cursorBefore);
        for (int i = 0; i < lists.getSize(); ++i)
        {
            pending.offer(PostingCursor{lists.get(i), 0});
        }

        DynArray<SearchPosting> unique;
        while (!pending.empty())
        {
            PostingCursor cursor = pending.popMin();
            const SearchPosting& posting = cursor.list->get(cursor.position);
            int count = unique.getSize();
            if (count == 0 || postingBefore(unique.get(count - 1), posting))
            {
                unique.push(posting);
            }
            if (++cursor.position < cursor.list->getSize())
            {
                pending.offer(cursor);
            }
        }
        return unique;
    }

    void applySavedOp(unsigned long long fileId, const Operation& op)
    {
        HashMap<std::string, bool> before(hashString), after(hashString);
        if (op.type != OP_INSERT)
        {
            collectTokens(op.oldText, before);
        }
        if (op.type != OP_DELETE)
        {
            collectTokens(op.newText, after);
        }

        DynArray<std::string> removed, added;
        before.collectKeys(removed);
        after.collectKeys(added);
        SearchPosting posting{fileId, op.lineId};
        for (int i = 0; i < removed.getSize(); ++i)
        {
            if (!after.contains(removed.get(i)))
            {
                remove(removed.get(i), posting);
            }
        }
        for (int i = 0; i < added.getSize(); ++i)
        {
            if (!before.contains(added.get(i)))
            {
                add(added.get(i), posting);
            }
        }
    }

    void addSavedDocument(unsigned long long fileId, const DocText& saved)
    {
        for (AVLNode* line = saved.getTree().first(); line != nullptr; line = AVLTree::next(line))
        {
            DynArray<std::string> tokens = tokenize(line->text);
            for (int i = 0; i < tokens.getSize(); ++i)
            {
                add(tokens.get(i), SearchPosting{fileId, line->lineId});
            }
        }
    }

    void purgeFile(unsigned long long fileId)
    {
        // Collect first because deleting keys can invalidate leaf links.
        struct Removal
        {
            std::string token;
            SearchPosting posting;
        };
        DynArray<Removal> removals;
        visitPostings([&](const std::string& token, const SearchPosting& posting)
        {
            if (posting.fileId == fileId)
            {
                removals.push(Removal{token, posting});
            }
            return true;
        });
        for (int i = 0; i < removals.getSize(); ++i)
        {
            const Removal& item = removals.get(i);
            remove(item.token, item.posting);
        }
    }

    template <typename Visitor>
    bool visitPostings(Visitor visit) const
    {
        for (const Node* leaf = firstLeaf(); leaf != nullptr; leaf = leaf->next)
        {
            for (int i = 0; i < leaf->count; ++i)
            {
                const Entry* entry = leaf->entries[i];
                for (int j = 0; j < entry->postings.getSize(); ++j)
                {
                    if (!visit(entry->token, entry->postings.get(j)))
                    {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    bool checkInvariants(std::string& problem) const
    {
        int leafDepth = -1;
        const Node* previous = nullptr;
        if (!checkNode(root, nullptr, 0, leafDepth, previous) || previous->next != nullptr)
        {
            problem = "bplus: invalid node, posting order, separator, or leaf link";
            return false;
        }
        return true;
    }
};

using SearchIndex = BPlusSearchIndex<3>;
