// data_structures.hpp
//
// The data structures the course grades, written by hand:
//   PriorityQueue  binary min-heap, for the event list and the zone waitlists
//   FifoQueue      first-in first-out queue, for the triage line
//   PatientIndex   hash map (PID -> Patient*), for O(1) lookup by patient id

#pragma once

#include <cstddef>
#include <utility>
#include <vector>

class Patient;

// ---------------------------------------------------------------------------
// PriorityQueue: a binary min-heap. A smaller key means a stronger claim.
// ---------------------------------------------------------------------------
template <typename Key, typename Item>
class PriorityQueue {
public:
    void push(const Key& key, const Item& item) {
        Entry entry;
        entry.key = key;
        entry.order = ++pushes_;
        entry.item = item;
        heap_.push_back(entry);
        siftUp(heap_.size() - 1);
    }

    Item pop() {
        Item top = heap_.front().item;
        Entry last = heap_.back();
        heap_.pop_back();
        if (!heap_.empty()) {
            heap_.front() = last;
            siftDown(0);
        }
        return top;
    }

    bool empty() const { return heap_.empty(); }
    std::size_t size() const { return heap_.size(); }
    const Item* peek() const { return heap_.empty() ? nullptr : &heap_.front().item; }
    Item* peekMutable() { return heap_.empty() ? nullptr : &heap_.front().item; }

    std::vector<Item> sortedItems() const {
        std::vector<Entry> copy = heap_;
        for (std::size_t i = 0; i < copy.size(); ++i) {
            for (std::size_t j = i + 1; j < copy.size(); ++j) {
                if (before(copy[j], copy[i])) std::swap(copy[i], copy[j]);
            }
        }
        std::vector<Item> items;
        for (std::size_t i = 0; i < copy.size(); ++i) items.push_back(copy[i].item);
        return items;
    }

private:
    struct Entry {
        Key key;
        unsigned long order;
        Item item;
    };

    std::vector<Entry> heap_;
    unsigned long pushes_ = 0;

    static bool before(const Entry& a, const Entry& b) {
        if (a.key < b.key) return true;
        if (b.key < a.key) return false;
        return a.order < b.order;
    }

    void siftUp(std::size_t index) {
        while (index > 0) {
            std::size_t parent = (index - 1) / 2;
            if (!before(heap_[index], heap_[parent])) break;
            std::swap(heap_[parent], heap_[index]);
            index = parent;
        }
    }

    void siftDown(std::size_t index) {
        const std::size_t size = heap_.size();
        while (true) {
            std::size_t left = 2 * index + 1;
            std::size_t right = left + 1;
            std::size_t best = index;
            if (left < size && before(heap_[left], heap_[best])) best = left;
            if (right < size && before(heap_[right], heap_[best])) best = right;
            if (best == index) return;
            std::swap(heap_[index], heap_[best]);
            index = best;
        }
    }
};

// ---------------------------------------------------------------------------
// FifoQueue: first in, first out. Kept as a circular buffer so popping from the
// front is O(1) instead of shifting the whole array.
// ---------------------------------------------------------------------------
template <typename Item>
class FifoQueue {
public:
    FifoQueue() : slots_(8), head_(0), count_(0) {}

    void push(const Item& item) {
        if (count_ == slots_.size()) grow();
        std::size_t tail = (head_ + count_) % slots_.size();
        slots_[tail] = item;
        ++count_;
    }

    Item pop() {
        Item item = slots_[head_];
        head_ = (head_ + 1) % slots_.size();
        --count_;
        return item;
    }

    bool empty() const { return count_ == 0; }
    std::size_t size() const { return count_; }

    std::vector<Item> items() const {
        std::vector<Item> out;
        for (std::size_t i = 0; i < count_; ++i) out.push_back(slots_[(head_ + i) % slots_.size()]);
        return out;
    }

private:
    std::vector<Item> slots_;
    std::size_t head_;
    std::size_t count_;

    void grow() {
        std::vector<Item> bigger(slots_.size() * 2);
        for (std::size_t i = 0; i < count_; ++i) bigger[i] = slots_[(head_ + i) % slots_.size()];
        slots_.swap(bigger);
        head_ = 0;
    }
};

// ---------------------------------------------------------------------------
// PatientIndex: a hash map from patient id to Patient*, chained buckets.
// ---------------------------------------------------------------------------
class PatientIndex {
public:
    PatientIndex() : buckets_(64), count_(0) {}

    void insert(int pid, Patient* patient) {
        std::vector<std::pair<int, Patient*>>& bucket = buckets_[bucketFor(pid)];
        for (std::size_t i = 0; i < bucket.size(); ++i) {
            if (bucket[i].first == pid) {
                bucket[i].second = patient;
                return;
            }
        }
        bucket.push_back(std::make_pair(pid, patient));
        ++count_;
    }

    Patient* find(int pid) const {
        const std::vector<std::pair<int, Patient*>>& bucket = buckets_[bucketFor(pid)];
        for (std::size_t i = 0; i < bucket.size(); ++i) {
            if (bucket[i].first == pid) return bucket[i].second;
        }
        return nullptr;
    }

    std::size_t size() const { return count_; }

private:
    std::vector<std::vector<std::pair<int, Patient*>>> buckets_;
    std::size_t count_;

    std::size_t bucketFor(int pid) const {
        return static_cast<std::size_t>(pid < 0 ? -pid : pid) % buckets_.size();
    }
};
