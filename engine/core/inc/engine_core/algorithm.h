#ifndef ENGINE_ALGORITHM_H_
#define ENGINE_ALGORITHM_H_

#include <engine_core/types.h>

namespace ENGINE {

    //-----------------------------------------------------------------------------
    // Helpers
    //-----------------------------------------------------------------------------

    template<typename T>
    inline const T& Min(const T& a, const T& b) {
        return (b < a) ? b : a;
    }

    template<typename T>
    inline const T& Max(const T& a, const T& b) {
        return (a < b) ? b : a;
    }

    template<typename T>
    inline void Swap(T& a, T& b) {
        T temp = static_cast<T&&>(a);
        a = static_cast<T&&>(b);
        b = static_cast<T&&>(temp);
    }

    template<typename T>
    void Reverse(T* data, u64 count) {
        if(!data || count < 2) return;

        u64 left = 0;
        u64 right = count - 1;

        while(left < right) {
            Swap(data[left], data[right]);
            ++left;
            --right;
        }
    }

    template<typename T>
    bool IsSorted(const T* data, u64 count) {
        if(!data || count < 2) return true;

        for(u64 i = 1; i < count; ++i) {
            if(data[i] < data[i - 1])
                return false;
        }

        return true;
    }

    template<typename T>
    bool IsReverseSorted(const T* data, u64 count) {
        if(!data || count < 2) return true;

        for(u64 i = 1; i < count; ++i) {
            if(data[i - 1] < data[i])
                return false;
        }

        return true;
    }

    //-----------------------------------------------------------------------------
    // Linear Search
    //-----------------------------------------------------------------------------

    template<typename T>
    i64 LinearSearch(const T* data, u64 count, const T& value) {
        if(!data) return -1;

        for(u64 i = 0; i < count; ++i) {
            if(data[i] == value)
                return static_cast<i64>(i);
        }
        return -1;
    }

    //-----------------------------------------------------------------------------
    // Binary Search
    //-----------------------------------------------------------------------------

    template<typename T>
    i64 BinarySearch(const T* data, u64 count, const T& value) {
        if(!data) return -1;

        u64 left = 0;
        u64 right = count;

        while(left < right) {
            const u64 mid = left + ((right - left) / 2);

            if(data[mid] == value)
                return static_cast<i64>(mid);

            if(data[mid] < value)
                left = mid + 1;
            else
                right = mid;
        }

        return -1;
    }

    //-----------------------------------------------------------------------------
    // Insertion Sort
    //-----------------------------------------------------------------------------

    template<typename T>
    void InsertionSort(T* data, u64 count) {
        if(!data || count < 2) return;

        for(u64 i = 1; i < count; ++i) {
            T key = data[i];
            u64 j = i;

            while(j > 0 && key < data[j - 1]) {
                data[j] = data[j - 1];
                --j;
            }

            data[j] = key;
        }
    }

    //-----------------------------------------------------------------------------
    // Quick Sort (Median of 3)
    //-----------------------------------------------------------------------------

    namespace {
        template<typename T>
        inline u64 MedianOfThreeIndex(T* data, u64 a, u64 b, u64 c) {
            const T& A = data[a];
            const T& B = data[b];
            const T& C = data[c];

            if(A < B) {
                if(B < C) return b;
                return (A < C) ? c : a;
            }
            else {
                if(A < C) return a;
                return (B < C) ? c : b;
            }
        }

        template<typename T>
        inline void InsertionSortRange(T* data, u64 begin, u64 end) {
            // end is exclusive
            for(u64 i = begin + 1; i < end; ++i) {
                T key = data[i];
                u64 j = i;

                while(j > begin && key < data[j - 1]) {
                    data[j] = data[j - 1];
                    --j;
                }

                data[j] = key;
            }
        }

        template<typename T>
        void QuickSort3WayImpl(T* data, u64 begin, u64 end) {
            // end is exclusive
            constexpr u64 insertionCutoff = 24;

            while(end - begin > insertionCutoff) {
                const u64 mid = begin + ((end - begin) / 2);
                const u64 pivotIndex = MedianOfThreeIndex(data, begin, mid, end - 1);
                const T pivot = data[pivotIndex];

                // Dutch national flag partition:
                // [begin, lt) < pivot
                // [lt, i) == pivot
                // [i, gt) unknown
                // [gt, end) > pivot
                u64 lt = begin;
                u64 i = begin;
                u64 gt = end;

                while(i < gt) {
                    if(data[i] < pivot) {
                        Swap(data[lt], data[i]);
                        ++lt;
                        ++i;
                    }
                    else if(pivot < data[i]) {
                        --gt;
                        Swap(data[i], data[gt]);
                    }
                    else {
                        ++i;
                    }
                }

                // Recurse smaller side first, loop on larger side.
                // This keeps stack depth much lower.
                const u64 leftCount = lt - begin;
                const u64 rightCount = end - gt;

                if(leftCount < rightCount) {
                    QuickSort3WayImpl(data, begin, lt);
                    begin = gt;
                }
                else {
                    QuickSort3WayImpl(data, gt, end);
                    end = lt;
                }
            }

            InsertionSortRange(data, begin, end);
        }
    }

    template<typename T>
    void QuickSortMedian3(T* data, u64 count) {
        if(!data || count < 2) return;
        QuickSort3WayImpl(data, 0, static_cast<i64>(count));
    }

    //-----------------------------------------------------------------------------
    // Heap Sort
    //-----------------------------------------------------------------------------

    namespace {
        template<typename T>
        void HeapSiftDown(T* data, u64 start, u64 end) {
            u64 root = start;

            while(true) {
                const u64 leftChild = root * 2 + 1;

                if(leftChild > end)
                    break;

                u64 swapIndex = root;

                if(data[swapIndex] < data[leftChild])
                    swapIndex = leftChild;

                const u64 rightChild = leftChild + 1;

                if(rightChild <= end && data[swapIndex] < data[rightChild])
                    swapIndex = rightChild;

                if(swapIndex == root)
                    return;

                Swap(data[root], data[swapIndex]);
                root = swapIndex;
            }
        }
    }

    template<typename T>
    void HeapSort(T* data, u64 count) {
        if(!data || count < 2) return;

        // Build max heap.
        for(i64 start = static_cast<i64>((count - 2) / 2); start >= 0; --start) {
            HeapSiftDown(data, static_cast<u64>(start), count - 1);
        }

        // Repeatedly move max element to the end.
        for(u64 end = count - 1; end > 0; --end) {
            Swap(data[0], data[end]);
            HeapSiftDown(data, 0, end - 1);
        }
    }

    //-----------------------------------------------------------------------------
    // Intro Sort
    //-----------------------------------------------------------------------------

    namespace {
        template<typename T>
        inline void HeapSiftDownRange(T* data, u64 begin, u64 start, u64 end) {
            // Heap indices are relative to begin.
            // end is inclusive relative index.
            u64 root = start;

            while(true) {
                const u64 leftChild = root * 2 + 1;

                if(leftChild > end)
                    break;

                u64 swapIndex = root;

                if(data[begin + swapIndex] < data[begin + leftChild])
                    swapIndex = leftChild;

                const u64 rightChild = leftChild + 1;

                if(rightChild <= end && data[begin + swapIndex] < data[begin + rightChild])
                    swapIndex = rightChild;

                if(swapIndex == root)
                    return;

                Swap(data[begin + root], data[begin + swapIndex]);
                root = swapIndex;
            }
        }

        template<typename T>
        inline void HeapSortRange(T* data, u64 begin, u64 end) {
            // end is exclusive
            const u64 count = end - begin;
            if(count < 2) return;

            for(i64 start = static_cast<i64>((count - 2) / 2); start >= 0; --start) {
                HeapSiftDownRange(data, begin, static_cast<u64>(start), count - 1);
            }

            for(u64 heapEnd = count - 1; heapEnd > 0; --heapEnd) {
                Swap(data[begin], data[begin + heapEnd]);
                HeapSiftDownRange(data, begin, 0, heapEnd - 1);
            }
        }

        inline u64 FloorLog2(u64 value) {
            u64 result = 0;

            while(value > 1) {
                value >>= 1;
                ++result;
            }

            return result;
        }

        template<typename T>
        void IntroSortImpl(T* data, u64 begin, u64 end, u64 depthLimit) {
            constexpr u64 insertionCutoff = 24;

            while(end - begin > insertionCutoff) {
                if(depthLimit == 0) {
                    HeapSortRange(data, begin, end);
                    return;
                }

                --depthLimit;

                const u64 mid = begin + ((end - begin) / 2);
                const u64 pivotIndex = MedianOfThreeIndex(data, begin, mid, end - 1);
                const T pivot = data[pivotIndex];

                u64 lt = begin;
                u64 i = begin;
                u64 gt = end;

                while(i < gt) {
                    if(data[i] < pivot) {
                        Swap(data[lt], data[i]);
                        ++lt;
                        ++i;
                    }
                    else if(pivot < data[i]) {
                        --gt;
                        Swap(data[i], data[gt]);
                    }
                    else {
                        ++i;
                    }
                }

                const u64 leftCount = lt - begin;
                const u64 rightCount = end - gt;

                if(leftCount < rightCount) {
                    IntroSortImpl(data, begin, lt, depthLimit);
                    begin = gt;
                }
                else {
                    IntroSortImpl(data, gt, end, depthLimit);
                    end = lt;
                }
            }

            InsertionSortRange(data, begin, end);
        }
    }

    template<typename T>
    void IntroSort(T* data, u64 count) {
        if(!data || count < 2) return;

        if(IsSorted(data, count))
            return;

        if(IsReverseSorted(data, count)) {
            Reverse(data, count);
            return;
        }

        const u64 depthLimit = 2 * FloorLog2(count);
        IntroSortImpl(data, 0, count, depthLimit);
    }

    //-----------------------------------------------------------------------------
    // Radix Sort
    //-----------------------------------------------------------------------------

    template<typename T>
    void RadixSort(T* data, u64 count);

    template<>
    inline void RadixSort<u32>(u32* data, u64 count) {
        if(!data || count < 2) return;

        if(IsSorted(data, count))
            return;

        u32* temp = new u32[count];

        constexpr u64 bucketCount = 256;
        constexpr u64 passCount = 4;

        u32* src = data;
        u32* dst = temp;

        for(u64 pass = 0; pass < passCount; ++pass) {
            u64 counts[bucketCount] = {};

            const u32 shift = static_cast<u32>(pass * 8);

            for(u64 i = 0; i < count; ++i) {
                const u32 bucket = (src[i] >> shift) & 0xFFu;
                ++counts[bucket];
            }

            u64 offsets[bucketCount] = {};
            u64 sum = 0;

            for(u64 i = 0; i < bucketCount; ++i) {
                offsets[i] = sum;
                sum += counts[i];
            }

            for(u64 i = 0; i < count; ++i) {
                const u32 value = src[i];
                const u32 bucket = (value >> shift) & 0xFFu;
                dst[offsets[bucket]++] = value;
            }

            Swap(src, dst);
        }

        if(src != data) {
            for(u64 i = 0; i < count; ++i)
                data[i] = src[i];
        }

        delete[] temp;
    }


    template<>
    inline void RadixSort<u64>(u64* data, u64 count) {
        if(!data || count < 2) return;

        if(IsSorted(data, count))
            return;

        u64* temp = new u64[count];

        constexpr u64 bucketCount = 256;
        constexpr u64 passCount = 8;

        u64* src = data;
        u64* dst = temp;

        for(u64 pass = 0; pass < passCount; ++pass) {
            u64 counts[bucketCount] = {};

            const u64 shift = pass * 8;

            for(u64 i = 0; i < count; ++i) {
                const u64 bucket = (src[i] >> shift) & 0xFFull;
                ++counts[bucket];
            }

            u64 offsets[bucketCount] = {};
            u64 sum = 0;

            for(u64 i = 0; i < bucketCount; ++i) {
                offsets[i] = sum;
                sum += counts[i];
            }

            for(u64 i = 0; i < count; ++i) {
                const u64 value = src[i];
                const u64 bucket = (value >> shift) & 0xFFull;
                dst[offsets[bucket]++] = value;
            }

            Swap(src, dst);
        }

        if(src != data) {
            for(u64 i = 0; i < count; ++i)
                data[i] = src[i];
        }

        delete[] temp;
    }

    //-----------------------------------------------------------------------------
    // Radix Sort (Key-Value)
    //-----------------------------------------------------------------------------

    template<typename Key, typename Value>
    void RadixSortKV(Key* keys, Value* values, u64 count);

    template<typename Value>
    inline void RadixSortKV(u32* keys, Value* values, u64 count) {
        if(!keys || !values || count < 2) return;

        if(IsSorted(keys, count))
            return;

        u32* tempKeys = new u32[count];
        Value* tempValues = new Value[count];

        constexpr u64 bucketCount = 256;
        constexpr u64 passCount = 4;

        u32* srcKeys = keys;
        u32* dstKeys = tempKeys;

        Value* srcValues = values;
        Value* dstValues = tempValues;

        for(u64 pass = 0; pass < passCount; ++pass) {
            u64 counts[bucketCount] = {};

            const u32 shift = static_cast<u32>(pass * 8);

            for(u64 i = 0; i < count; ++i) {
                const u32 bucket = (srcKeys[i] >> shift) & 0xFFu;
                ++counts[bucket];
            }

            u64 offsets[bucketCount] = {};
            u64 sum = 0;

            for(u64 i = 0; i < bucketCount; ++i) {
                offsets[i] = sum;
                sum += counts[i];
            }

            for(u64 i = 0; i < count; ++i) {
                const u32 key = srcKeys[i];
                const u32 bucket = (key >> shift) & 0xFFu;
                const u64 out = offsets[bucket]++;

                dstKeys[out] = key;
                dstValues[out] = srcValues[i];
            }

            Swap(srcKeys, dstKeys);
            Swap(srcValues, dstValues);
        }

        if(srcKeys != keys) {
            for(u64 i = 0; i < count; ++i) {
                keys[i] = srcKeys[i];
                values[i] = srcValues[i];
            }
        }

        delete[] tempValues;
        delete[] tempKeys;
    }

    template<typename Value>
    inline void RadixSortKV(u64* keys, Value* values, u64 count) {
        if(!keys || !values || count < 2) return;

        if(IsSorted(keys, count))
            return;

        u64* tempKeys = new u64[count];
        Value* tempValues = new Value[count];

        constexpr u64 bucketCount = 256;
        constexpr u64 passCount = 8;

        u64* srcKeys = keys;
        u64* dstKeys = tempKeys;

        Value* srcValues = values;
        Value* dstValues = tempValues;

        for(u64 pass = 0; pass < passCount; ++pass) {
            u64 counts[bucketCount] = {};

            const u64 shift = pass * 8;

            for(u64 i = 0; i < count; ++i) {
                const u64 bucket = (srcKeys[i] >> shift) & 0xFFull;
                ++counts[bucket];
            }

            u64 offsets[bucketCount] = {};
            u64 sum = 0;

            for(u64 i = 0; i < bucketCount; ++i) {
                offsets[i] = sum;
                sum += counts[i];
            }

            for(u64 i = 0; i < count; ++i) {
                const u64 key = srcKeys[i];
                const u64 bucket = (key >> shift) & 0xFFull;
                const u64 out = offsets[bucket]++;

                dstKeys[out] = key;
                dstValues[out] = srcValues[i];
            }

            Swap(srcKeys, dstKeys);
            Swap(srcValues, dstValues);
        }

        if(srcKeys != keys) {
            for(u64 i = 0; i < count; ++i) {
                keys[i] = srcKeys[i];
                values[i] = srcValues[i];
            }
        }

        delete[] tempValues;
        delete[] tempKeys;
    }

    //-----------------------------------------------------------------------------
    // Merge Sort
    //-----------------------------------------------------------------------------

    namespace {
        template<typename T>
        void MergeRanges(T* data, T* temp, u64 begin, u64 mid, u64 end) {
            u64 left = begin;
            u64 right = mid;
            u64 out = begin;

            while(left < mid && right < end) {
                // Stable: left wins when equivalent.
                if(data[right] < data[left])
                    temp[out++] = data[right++];
                else
                    temp[out++] = data[left++];
            }

            while(left < mid)
                temp[out++] = data[left++];

            while(right < end)
                temp[out++] = data[right++];

            for(u64 i = begin; i < end; ++i)
                data[i] = temp[i];
        }

        template<typename T>
        void MergeSortImpl(T* data, T* temp, u64 begin, u64 end) {
            constexpr u64 insertionCutoff = 32;

            const u64 count = end - begin;
            if(count <= insertionCutoff) {
                InsertionSortRange(data, begin, end);
                return;
            }

            const u64 mid = begin + (count / 2);

            MergeSortImpl(data, temp, begin, mid);
            MergeSortImpl(data, temp, mid, end);

            // Already ordered; preserve stability and skip merge.
            if(!(data[mid] < data[mid - 1]))
                return;

            MergeRanges(data, temp, begin, mid, end);
        }
    }

    template<typename T>
    void MergeSort(T* data, u64 count) {
        if(!data || count < 2) return;

        if(IsSorted(data, count))
            return;

        if(IsReverseSorted(data, count)) {
            Reverse(data, count);
            return;
        }

        T* temp = new T[count];

        MergeSortImpl(data, temp, 0, count);

        delete[] temp;
    }

    //-----------------------------------------------------------------------------
    // Tim Sort
    //-----------------------------------------------------------------------------

    namespace {
        template<typename T>
        u64 CountAscendingRun(T* data, u64 begin, u64 end) {
            u64 i = begin + 1;

            while(i < end && !(data[i] < data[i - 1]))
                ++i;

            return i - begin;
        }

        template<typename T>
        u64 CountRunAndMakeAscending(T* data, u64 begin, u64 end) {
            if(begin + 1 >= end)
                return 1;

            u64 i = begin + 1;

            if(data[i] < data[begin]) {
                // Descending run.
                while(i < end && data[i] < data[i - 1])
                    ++i;

                Reverse(data + begin, i - begin);
            }
            else {
                // Ascending run.
                while(i < end && !(data[i] < data[i - 1]))
                    ++i;
            }

            return i - begin;
        }

        inline u64 TimSortMinRun(u64 count) {
            // Standard-ish minrun calculation: result in [32, 64].
            u64 r = 0;

            while(count >= 64) {
                r |= count & 1;
                count >>= 1;
            }

            return count + r;
        }

        struct TimRun {
            u64 begin;
            u64 count;
        };

        template<typename T>
        void TimMergeCollapse(T* data, T* temp, TimRun* runs, u64& runCount) {
            while(runCount > 1) {
                bool shouldMerge = false;
                u64 mergeIndex = 0;

                if(runCount >= 3) {
                    const u64 A = runs[runCount - 3].count;
                    const u64 B = runs[runCount - 2].count;
                    const u64 C = runs[runCount - 1].count;

                    if(A <= B + C) {
                        shouldMerge = true;
                        mergeIndex = (A < C) ? runCount - 3 : runCount - 2;
                    }
                    else if(B <= C) {
                        shouldMerge = true;
                        mergeIndex = runCount - 2;
                    }
                }
                else {
                    const u64 B = runs[runCount - 2].count;
                    const u64 C = runs[runCount - 1].count;

                    if(B <= C) {
                        shouldMerge = true;
                        mergeIndex = runCount - 2;
                    }
                }

                if(!shouldMerge)
                    break;

                const u64 begin = runs[mergeIndex].begin;
                const u64 mid = runs[mergeIndex].begin + runs[mergeIndex].count;
                const u64 end = runs[mergeIndex + 1].begin + runs[mergeIndex + 1].count;

                MergeRanges(data, temp, begin, mid, end);

                runs[mergeIndex].count += runs[mergeIndex + 1].count;

                for(u64 i = mergeIndex + 1; i + 1 < runCount; ++i)
                    runs[i] = runs[i + 1];

                --runCount;
            }
        }

        template<typename T>
        void TimMergeForceCollapse(T* data, T* temp, TimRun* runs, u64& runCount) {
            while(runCount > 1) {
                u64 mergeIndex = runCount - 2;

                if(runCount >= 3) {
                    const u64 A = runs[runCount - 3].count;
                    const u64 C = runs[runCount - 1].count;

                    if(A < C)
                        mergeIndex = runCount - 3;
                }

                const u64 begin = runs[mergeIndex].begin;
                const u64 mid = runs[mergeIndex].begin + runs[mergeIndex].count;
                const u64 end = runs[mergeIndex + 1].begin + runs[mergeIndex + 1].count;

                MergeRanges(data, temp, begin, mid, end);

                runs[mergeIndex].count += runs[mergeIndex + 1].count;

                for(u64 i = mergeIndex + 1; i + 1 < runCount; ++i)
                    runs[i] = runs[i + 1];

                --runCount;
            }
        }
    }

    template<typename T>
    void TimSort(T* data, u64 count, u32 minRun = 0) {
        if(!data || count < 2) return;

        if(IsSorted(data, count))
            return;

        if(IsReverseSorted(data, count)) {
            Reverse(data, count);
            return;
        }

        // Resolve minRun
        u64 resolvedMinRun = minRun;

        if(resolvedMinRun == 0)
            resolvedMinRun = TimSortMinRun(count);

        // Clamp to sane bounds
        if(resolvedMinRun < 16) resolvedMinRun = 16;
        if(resolvedMinRun > 128) resolvedMinRun = 128;
        if(resolvedMinRun > count) resolvedMinRun = count;

        T* temp = new T[count];
        TimRun* runs = new TimRun[count];

        u64 runCount = 0;
        u64 i = 0;

        while(i < count) {
            u64 runLen = CountRunAndMakeAscending(data, i, count);

            const u64 remaining = count - i;
            const u64 forcedRun = Min(resolvedMinRun, remaining);

            if(runLen < forcedRun) {
                InsertionSortRange(data, i, i + forcedRun);
                runLen = forcedRun;
            }

            runs[runCount++] = TimRun{ i, runLen };
            TimMergeCollapse(data, temp, runs, runCount);

            i += runLen;
        }

        TimMergeForceCollapse(data, temp, runs, runCount);

        delete[] runs;
        delete[] temp;
    }
}

#endif