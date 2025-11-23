#ifndef MYTINYSTL_ALLOC_H_
#define MYTINYSTL_ALLOC_H_

#include <new>
#include <cstddef>
#include <cstdlib> // for malloc, free
#include <cstring> // for memcpy

namespace mystl
{

    // 联合体：链表节点
    union FreeList
    {
        FreeList* next;
        char data[1];
    };

	// SGI 标准配置：8字节对齐，最大128字节内存块
    enum
    {
        EAlign = 8,
        EMaxBytes = 128,
        EFreeListsNumber = 16 // EMaxBytes / EAlign
    };

    
    class alloc
    {
    private:
        static inline char* start_free = nullptr;
        static inline char* end_free = nullptr;
        static inline size_t heap_size = 0;

        static inline FreeList* free_list[EFreeListsNumber] = 
        {   nullptr,nullptr,nullptr,nullptr,
            nullptr,nullptr,nullptr,nullptr, 
            nullptr,nullptr,nullptr,nullptr, 
            nullptr,nullptr,nullptr,nullptr, 
        };

    public:
        static void* allocate(size_t n);
        static void  deallocate(void* p, size_t n);

    private:
        // 核心算法全部简化为标准 8 字节对齐
        static size_t M_round_up(size_t bytes);
        static size_t M_freelist_index(size_t bytes);
        static void* M_refill(size_t n);
        static char* M_chunk_alloc(size_t size, size_t& nobj);
    };

    // 向上取整到 8 的倍数
    // 其实等同于((x+7)/8)*8
    inline size_t alloc::M_round_up(size_t bytes)
    {
        return ((bytes + EAlign - 1) & ~(EAlign - 1));
    }

    // 确定下标，除8减一
    inline size_t alloc::M_freelist_index(size_t bytes)
    {
        return ((bytes + EAlign - 1) / EAlign - 1);
    }

    inline void* alloc::allocate(size_t n)
    {
        // 超过 128 字节，直接交给 malloc
        if (n > (size_t)EMaxBytes)
        {
            return operator new(n);
        }

        // 1. 找到对应的链表下标
        size_t index = M_freelist_index(n);

        FreeList* result = free_list[index];

        if (result == nullptr)
        {
            return M_refill(M_round_up(n));
        }

        free_list[index] = result->next;

        return result;
    }

    inline void alloc::deallocate(void* p, size_t n)
    {
        if (n > (size_t)EMaxBytes)
        {
            operator delete(p);
            return;
        }


        size_t index = M_freelist_index(n);
        FreeList* q = (FreeList*)p;

        q->next = free_list[index];
        free_list[index] = q;
    }

    // --------------------------------------------------------
    // 内存池核心逻辑
    // --------------------------------------------------------

    void* alloc::M_refill(size_t n)
    {
        //n=size
        size_t nblock = 20; // 实际的block个数

        // 注意：nblock 是引用传递，如果内存池不够，可能会被改小
        char* chunk = M_chunk_alloc(n, nblock);

        if (nblock == 1) return chunk;

        FreeList* my_free_list;
        FreeList* result;
        FreeList* current_obj;
        FreeList* next_obj;

        size_t index = M_freelist_index(n);

        result = (FreeList*)chunk; 
        free_list[index]= (FreeList*)(chunk + n);

        current_obj = (FreeList*)(chunk + n);
		//能运行到这里就代表free_list这个位置已经没有东西了，所以才不用考虑原来的部分
        for (size_t i = 1; ; ++i)
        {
			//这个转换成char*是为了指针运算，让其加n个字节，而不是n个FreeList大小
            next_obj = (FreeList*)((char*)current_obj + n);

            if (nblock - 1 == i) // 到了最后一块
            {
                current_obj->next = nullptr;
                break;
            }
            else
            {
                current_obj->next = next_obj;
                current_obj = next_obj;
            }
        }

        return result;
    }
    //负责内存池即start至end
    char* alloc::M_chunk_alloc(size_t size, size_t& nblock)
    {
        char* result;
        size_t total_bytes = size * nblock;
        size_t bytes_left = end_free - start_free;

        // 内存池充足
        if (bytes_left >= total_bytes)
        {
            result = start_free;
            start_free += total_bytes;
            return result;
        }
        // 水量不够 total，
        else if (bytes_left >= size)
        {
            nblock = bytes_left / size; // 能给几个给几个
            total_bytes = size * nblock;
            result = start_free;
            start_free += total_bytes;
            return result;
        }
        // 连 1 个都不够，彻底枯竭
        else
        {
            if (bytes_left > 0)
            {
                size_t index = M_freelist_index(bytes_left);
                // 头插法
                ((FreeList*)start_free)->next = free_list[index];
                free_list[index] = (FreeList*)start_free;
            }
            // 策略：2倍需求 + 随申请次数增加的附加量
            size_t bytes_to_get = 2 * total_bytes + M_round_up(heap_size >> 4);
            try
            {
                start_free = (char*)operator new(bytes_to_get);
            }
            // 4. 没招了
            catch (const std::bad_alloc&)
            {
                FreeList* p;
                // 试着在更大的桶里找找有没有能借的
                for (size_t i = size; i <= EMaxBytes; i += EAlign)
                {
                    size_t index = M_freelist_index(i);
                    p = free_list[index];
                    if (p) 
                    {
                        free_list[index] = p->next;

                        start_free = (char*)p;
                        end_free = start_free + i;

                        return M_chunk_alloc(size, nblock);
                    }
                }
                // 实在没招了
                end_free = nullptr; 
                throw std::bad_alloc();
            }
            // 成功
            heap_size += bytes_to_get;
            end_free = start_free + bytes_to_get;

            return M_chunk_alloc(size, nblock);
        }
    }

} // namespace mystl
#endif // !MYTINYSTL_ALLOC_H_
