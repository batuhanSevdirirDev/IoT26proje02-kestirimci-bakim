#pragma once

#include <stddef.h>
#include <stdint.h>

// Sabit kapasiteli, halka biçiminde bir dizi. En eski eleman başta, en yeni eleman sondadır.
// Dizi doluyken eleman eklenirse en eski eleman atılır ve atılan eleman sayısı bir artar.
// Bellek ayırmaz; bütün elemanlar nesnenin içinde durur.
// Birden fazla görevden aynı anda kullanılmamalıdır; kilit içermez.
template <typename T, size_t Capacity>
class RingBuffer {
  static_assert(Capacity > 0, "RingBuffer kapasitesi 0 olamaz");

 public:
  // Elemanı sona ekler. Dizi doluysa önce en eski elemanı atar ve false döner; yeni eleman yine eklenir.
  bool push(const T& item) {
    bool droppedOldest = false;
    if (count_ == Capacity) {
      head_ = (head_ + 1) % Capacity;
      count_--;
      droppedCount_++;
      droppedOldest = true;
    }
    items_[(head_ + count_) % Capacity] = item;
    count_++;
    return !droppedOldest;
  }

  // En eski elemanı item'a kopyalar ve diziden çıkarır. Dizi boşsa false döner.
  bool pop(T& item) {
    if (count_ == 0) return false;
    item = items_[head_];
    dropFront();
    return true;
  }

  // En eski elemanı kopyalamadan çıkarır. Dizi boşsa false döner.
  bool dropFront() {
    if (count_ == 0) return false;
    head_ = (head_ + 1) % Capacity;
    count_--;
    return true;
  }

  // index'inci elemanı döndürür; 0 en eski elemandır. index, size()'tan küçük olmalıdır.
  T& at(size_t index) { return items_[(head_ + index) % Capacity]; }
  const T& at(size_t index) const { return items_[(head_ + index) % Capacity]; }

  // index'inci elemanı siler; arkasındaki elemanlar bir öne kayar. index geçersizse false döner.
  bool eraseAt(size_t index) {
    if (index >= count_) return false;
    for (size_t i = index; i + 1 < count_; i++) at(i) = at(i + 1);
    count_--;
    return true;
  }

  void clear() {
    head_ = 0;
    count_ = 0;
  }

  size_t size() const { return count_; }
  bool empty() const { return count_ == 0; }
  bool full() const { return count_ == Capacity; }
  static constexpr size_t capacity() { return Capacity; }
  // Dizi doluyken yeni eleman eklendiği için atılan eleman sayısı (açılıştan beri).
  uint32_t droppedCount() const { return droppedCount_; }

 private:
  T items_[Capacity];
  size_t head_ = 0;
  size_t count_ = 0;
  uint32_t droppedCount_ = 0;
};
