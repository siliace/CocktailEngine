#ifndef COCKTAILENGINE_CORE_ARRAY_HPP
#define COCKTAILENGINE_CORE_ARRAY_HPP

#include <CocktailEngine/Core/Memory/Allocator/AllocatorUtils.hpp>
#include <CocktailEngine/Core/Memory/Allocator/SizedHeapAllocator.hpp>
#include <CocktailEngine/Core/Memory/Asan.hpp>
#include <CocktailEngine/Core/Memory/ObjectMemoryUtils.hpp>
#include <CocktailEngine/Core/Utility/FunctionTraits.hpp>
#include <CocktailEngine/Core/Utility/Optional.hpp>

namespace Ck
{
    /**
     * \brief Template class implementing a dynamic contiguous array
     *
     * This container owns its memory, grows dynamically, and provides
     * value semantics (copyable and movable).
     *
     * \tparam E Element type stored in the array
     * \tparam TAllocator Allocator used for memory management
     */
    template <typename E, typename TAllocator = HeapAllocator>
    class Array
    {
        template <typename, typename>
        friend class Array;

    public:

        class Iterator;
        class ConstIterator;

        /**
         * \brief Type of elements stored in the array.
         */
        using ElementType = E;

        /**
         * \brief Allocator type used by this array.
         */
        using AllocatorType = TAllocator;

        /**
         * \brief Type used for sizes and indices.
         */
        using SizeType = typename TAllocator::SizeType;

        /**
         * \brief Allocator rebound to the element type.
         */
        using ElementAllocatorType = typename TAllocator::template ForType<E>;

        /**
         * \brief Iterator used to traverse an Array instance
         *
         * This iterator provides access to the elements of an Array.
         * It internally stores a pointer to an index and allows forward
         * and backward navigation within the Array.
         */
        class Iterator
        {
        public:

            using value_type = E;
            using difference_type = std::make_signed_t<SizeType>;
            using pointer = E*;
            using reference = E&;
            using iterator_category = std::random_access_iterator_tag;

            /**
             * \brief Constructor
             *
             * Creates an iterator positioned at the element located at the given index
             * from the head of the array. If \p firstIndex exceeds the array boundaries,
             * the iterator becomes invalid.
             *
             * \param owner The list to iterate through
             * \param firstIndex Number of steps to advance from the head
             */
            explicit Iterator(Array& owner, SizeType firstIndex = 0) :
                mOwner(&owner),
                mValue(owner.GetData())
            {
                Advance(firstIndex);
            }

            /**
             * \brief Copy constructor
             *
             * \param other Iterator to copy
             */
            Iterator(const Iterator& other) = default;

            /**
             * \brief Copy assignment operator
             *
             * \param other Iterator to copy
             *
             * \return Reference to this iterator
             */
            Iterator& operator=(const Iterator& other) noexcept = default;

            /**
             * \brief Move the iterator backward
             *
             * Moves the iterator to the previous index \p count times. If the beginning
             * of the list is reached, the iterator becomes invalid.
             *
             * \param count Number of steps to move backward
             *
             * \return A reference to this iterator after rewinding
             */
            Iterator& Rewind(SizeType count = 1)
            {
                mValue -= count;

                return *this;
            }

            /**
             * \brief Move the iterator forward
             *
             * Moves the iterator to the next index \p count times. If the end of the
             * array is reached, the iterator becomes invalid.
             *
             * \param count Number of steps to move forward
             *
             * \return A reference to this iterator after advancing
             */
            Iterator& Advance(SizeType count = 1)
            {
                mValue += count;

                return *this;
            }

            /**
             * \brief Check whether the iterator points to a valid element
             *
             * \return \c true if the iterator is valid, \c false otherwise
             */
            bool IsValid() const
            {
                return mValue >= mOwner->GetData() && mValue < mOwner->GetData() + mOwner->GetSize();
            }

            /**
             * \brief Get the value referenced by the iterator
             *
             * \return A reference to the stored value
             */
            E& GetValue()
            {
                return *mValue;
            }

            /**
             * \brief Get the value referenced by the iterator
             *
             * \return A constant reference to the stored value
             */
            const E& GetValue() const
            {
                return *mValue;
            }

            /**
             * \brief Create a new iterator pointing to the previous index
             *
             * \return A new iterator positioned on the previous element
             */
            Iterator Previous() const
            {
                Iterator previous(*this);
                previous.Rewind();

                return previous;
            }

            /**
             * \brief Create a new iterator pointing to the next index
             *
             * \return A new iterator positioned on the next element
             */
            Iterator Next() const
            {
                Iterator next(*this);
                next.Advance();

                return next;
            }

            /**
             * \brief Equality comparison operator
             *
             * Two iterators are considered equal if they both point to the same index
             * in the Array.
             *
             * \param other The iterator to compare with
             *
             * \return \c true if both iterators reference the same index, otherwise \c false
             */
            bool operator==(const Iterator& other) const
            {
                return mValue == other.mValue;
            }

            /**
             * \brief Inequality comparison operator
             *
             * This operator returns the logical negation of operator==. Two iterators
             * are considered different if they reference different indexes in the Array,
             * or if one is valid while the other represents the end iterator.
             *
             * \param other The iterator to compare with
             *
             * \return \c true if the iterators do not reference the same index, otherwise \c false
             */
            bool operator!=(const Iterator& other) const
            {
                return !(*this == other);
            }

            /**
             * \brief Checks if the iterator points to an element that is strictly before another iterator
             *
             * This operator allows comparison of positions within the same array.
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element before \p rhs, otherwise \c false
             */
            bool operator<(const Iterator& rhs) const
            {
                return mValue < rhs.mValue;
            }

            /**
             * \brief Checks if the iterator points to an element that is before or equal to another iterator
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element before or at the same position as \p rhs, otherwise \c false
             */
            bool operator<=(const Iterator& rhs) const
            {
                return !(rhs < *this);
            }

            /**
             * \brief Checks if the iterator points to an element that is strictly after another iterator
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element after \p rhs, otherwise \c false
             */
            bool operator>(const Iterator& rhs) const
            {
                return rhs < *this;
            }

            /**
             * \brief Checks if the iterator points to an element that is after or equal to another iterator
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element after or at the same position as \p rhs, otherwise \c false
             */
            bool operator>=(const Iterator& rhs) const
            {
                return !(*this < rhs);
            }

            /**
             * \brief Returns a new iterator advanced by \p count positions
             *
             * The iterator is copied and moved forward \p count times using the
             * increment operation. If the end of the list is reached before completing
             * all steps, the resulting iterator becomes invalid.
             *
             * \param count Number of positions to advance
             *
             * \return A new iterator moved forward by \p count steps
             */
            Iterator operator+(difference_type count) const
            {
                Iterator it(*this);
                it.mValue += count;

                return it;
            }

            /**
             * \brief Advances the iterator by a given offset
             *
             * Moves the current iterator forward by \p count positions.
             *
             * \param count Number of positions to advance
             *
             * \return A reference to this iterator after advancing
             */
            Iterator& operator+=(difference_type count)
            {
                mValue += count;

                return *this;
            }

            /**
             * \brief Adds an offset to an iterator (friend function)
             *
             * This allows expressions like \c 5 + it.
             *
             * \param count Number of positions to advance
             * \param lhs The iterator to advance
             *
             * \return A new iterator advanced by \p count positions
             */
            friend Iterator operator+(difference_type count, Iterator lhs)
            {
                return lhs + count;
            }

            /**
             * \brief Returns a new iterator moved backward by \p count positions.
             *
             * The iterator is copied and moved backward \p count times using the
             * decrement operation. If the beginning of the list is exceeded, the
             * resulting iterator becomes invalid.
             *
             * \param count Number of positions to rewind
             *
             * \return A new iterator moved backward by \p count steps
             */
            Iterator operator-(difference_type count) const
            {
                Iterator it(*this);
                it.mValue -= count;

                return it;
            }

            /**
             * \brief Moves the iterator backward by a given offset
             *
             * Decrements the current iterator by \p count positions.
             *
             * \param count Number of positions to rewind
             *
             * \return A reference to this iterator after rewinding
             */
            Iterator& operator-=(difference_type count) const
            {
                mValue -= count;

                return *this;
            }

            /**
             * \brief Computes the distance between two iterators
             *
             * Returns the number of elements between \c this and \p other. The result is positive
             * if \c this comes after \p other, negative otherwise.
             *
             * \param other The iterator to compute the distance from
             *
             * \return The signed distance between the two iterators
             */
            difference_type operator-(const Iterator& other) const
            {
                return mValue - other.mValue;
            }

            /**
             * \brief Advances the iterator to the next element
             *
             * Moves the iterator to the next index in the Array. If the iterator is
             * already invalid (i.e., at the end), it remains invalid. The updated iterator
             * is returned, matching standard forward-iterator semantics.
             *
             * \return A reference to this iterator after incrementing
             */
            Iterator& operator++()
            {
                Advance();
                return *this;
            }

            /**
             * \brief Advances the iterator to the next index
             *
             * Returns a copy of the iterator before it was incremented, then moves this
             * iterator to the next index. This follows the usual semantics of the postfix
             * increment operator.
             *
             * \return A copy of the iterator prior to incrementing
             */
            Iterator operator++(int)
            {
                Iterator current(*this);
                Advance();

                return current;
            }

            /**
             * \brief Moves the iterator to the previous element
             *
             * Decrements the iterator by moving it to the previous index. If the iterator
             * is invalid or already at the beginning, the result is implementation-defined,
             * but generally the iterator becomes invalid. This operation is only valid if
             * the iterator type supports backward navigation.
             *
             * \return A reference to this iterator after decrementing
             */
            Iterator& operator--()
            {
                Rewind();
                return *this;
            }

            /**
             * \brief Moves the iterator to the previous element
             *
             * Returns a copy of the iterator before it was decremented, then moves this
             * iterator to the previous index. Follows standard postfix decrement semantics.
             *
             * \return A copy of the iterator prior to decrementing
             */
            Iterator operator--(int)
            {
                Iterator current(*this);
                Rewind();

                return current;
            }

            /**
             * \brief Provides read-only pointer access to the stored value
             *
             * This operator enables pointer-style access to the element referenced by the
             * iterator.
             *
             * Calling this operator on an invalid iterator (i.e., when the iterator does not
             * reference an index) results in undefined behavior.
             *
             * \return A pointer to the constant value stored in the current index
             */
            E* operator->() const
            {
                return mValue;
            }

            /**
             * \brief Dereferences the iterator and returns a read-only reference to the value
             *
             * This operator provides access to the value stored in the index pointed to by the
             * iterator. Calling this operator on an invalid iterator (i.e., when \ref IsValid
             * returns false) results in undefined behavior.
             *
             * \return A constant reference to the value of the current index
             */
            E& operator*() const
            {
                return *mValue;
            }

        private:

            friend class ConstIterator;

            Array* mOwner;
            E* mValue;
        };

        /**
         * \brief Constant iterator used to traverse an Array instance
         *
         * This iterator provides read-only access to the elements of an Array.
         * It internally stores a pointer to an index and allows forward
         * and backward navigation within the Array.
         */
        class ConstIterator
        {
        public:

            using value_type = E;
            using difference_type = SizeType;
            using pointer = const E*;
            using reference = const E&;
            using iterator_category = std::random_access_iterator_tag;

            /**
             * \brief Constructor
             *
             * Creates an iterator positioned at the element located at the given index
             * from the head of the array. If \p firstIndex exceeds the array boundaries,
             * the iterator becomes invalid.
             *
             * \param owner The list to iterate through
             * \param firstIndex Number of steps to advance from the head
             */
            explicit ConstIterator(const Array& owner, SizeType firstIndex = 0) :
                mOwner(&owner),
                mValue(owner.GetData())
            {
                Advance(firstIndex);
            }

            /**
             * \brief Construct from non-const iterator
             *
             * \param other Non-const iterator to copy
             */
            ConstIterator(Iterator other) :
                mOwner(other.mOwner),
                mValue(other.mValue)
            {
                /// Nothing
            }

            /**
             * \brief Copy constructor
             *
             * \param other Iterator to copy
             */
            ConstIterator(const ConstIterator& other) = default;

            /**
             * \brief Copy assignment from non-const iterator
             *
             * \param other Non-const iterator to copy
             *
             * \return Reference to this iterator
             */
            ConstIterator& operator=(const Iterator& other) noexcept
            {
                mOwner = other.mOwner;
                mValue = other.mValue;

                return *this;
            }

            /**
             * \brief Copy assignment operator
             *
             * \param other Iterator to copy
             *
             * \return Reference to this iterator
             */
            ConstIterator& operator=(const ConstIterator& other) noexcept = default;

            /**
             * \brief Move the iterator backward
             *
             * Moves the iterator to the previous index \p count times. If the beginning
             * of the list is reached, the iterator becomes invalid.
             *
             * \param count Number of steps to move backward
             *
             * \return A reference to this iterator after rewinding
             */
            ConstIterator& Rewind(SizeType count = 1)
            {
                mValue -= count;

                return *this;
            }

            /**
             * \brief Move the iterator forward
             *
             * Moves the iterator to the next index \p count times. If the end of the
             * array is reached, the iterator becomes invalid.
             *
             * \param count Number of steps to move forward
             *
             * \return A reference to this iterator after advancing
             */
            ConstIterator& Advance(SizeType count = 1)
            {
                mValue += count;

                return *this;
            }

            /**
             * \brief Check whether the iterator points to a valid element
             *
             * \return \c true if the iterator is valid, \c false otherwise
             */
            bool IsValid() const
            {
                return mValue >= mOwner->GetData() && mValue < mOwner->GetData() + mOwner->GetSize();
            }

            /**
             * \brief Get the value referenced by the iterator
             *
             * \return A constant reference to the stored value
             */
            const E& GetValue() const
            {
                return *mValue;
            }

            /**
             * \brief Create a new iterator pointing to the previous index
             *
             * \return A new iterator positioned on the previous element
             */
            ConstIterator Previous() const
            {
                ConstIterator previous(*this);
                previous.Rewind();

                return previous;
            }

            /**
             * \brief Create a new iterator pointing to the next index
             *
             * \return A new iterator positioned on the next element
             */
            ConstIterator Next() const
            {
                ConstIterator next(*this);
                next.Advance();

                return next;
            }

            /**
             * \brief Equality comparison operator
             *
             * Two iterators are considered equal if they both point to the same index
             * in the Array.
             *
             * \param rhs The iterator to compare with
             *
             * \return \c true if both iterators reference the same index, otherwise \c false
             */
            bool operator==(const ConstIterator& rhs) const
            {
                return mValue == rhs.mValue;
            }

            /**
             * \brief Inequality comparison operator
             *
             * This operator returns the logical negation of operator==. Two iterators
             * are considered different if they reference different indexes in the Array,
             * or if one is valid while the other represents the end iterator.
             *
             * \param rhs The iterator to compare with
             *
             * \return \c true if the iterators do not reference the same index, otherwise \c false
             */
            bool operator!=(const ConstIterator& rhs) const
            {
                return !(*this == rhs);
            }

            /**
             * \brief Checks if the iterator points to an element that is strictly before another iterator
             *
             * This operator allows comparison of positions within the same array.
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element before \p rhs, otherwise \c false
             */
            bool operator<(const ConstIterator& rhs) const
            {
                return mValue < rhs.mValue;
            }

            /**
             * \brief Checks if the iterator points to an element that is before or equal to another iterator
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element before or at the same position as \p rhs, otherwise \c false
             */
            bool operator<=(const ConstIterator& rhs) const
            {
                return !(rhs < *this);
            }

            /**
             * \brief Checks if the iterator points to an element that is strictly after another iterator
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element after \p rhs, otherwise \c false
             */
            bool operator>(const ConstIterator& rhs) const
            {
                return rhs < *this;
            }

            /**
             * \brief Checks if the iterator points to an element that is after or equal to another iterator
             *
             * \param rhs The iterator to compare against
             *
             * \return \c true if this iterator points to an element after or at the same position as \p rhs, otherwise \c false
             */
            bool operator>=(const ConstIterator& rhs) const
            {
                return !(*this < rhs);
            }

            /**
             * \brief Returns a new iterator advanced by \p count positions
             *
             * The iterator is copied and moved forward \p count times using the
             * increment operation. If the end of the list is reached before completing
             * all steps, the resulting iterator becomes invalid.
             *
             * \param count Number of positions to advance
             *
             * \return A new iterator moved forward by \p count steps
             */
            ConstIterator operator+(difference_type count) const
            {
                ConstIterator it(*this);
                it.mValue += count;

                return it;
            }

            /**
             * \brief Advances the iterator by a given offset
             *
             * Moves the current iterator forward by \p count positions.
             *
             * \param count Number of positions to advance
             *
             * \return A reference to this iterator after advancing
             */
            ConstIterator& operator+=(difference_type count)
            {
                mValue += count;

                return *this;
            }

            /**
             * \brief Adds an offset to an iterator (friend function)
             *
             * This allows expressions like \c 5 + it.
             *
             * \param count Number of positions to advance
             * \param lhs The iterator to advance
             *
             * \return A new iterator advanced by \p count positions
             */
            friend ConstIterator operator+(difference_type count, ConstIterator lhs)
            {
                return lhs + count;
            }

            /**
             * \brief Returns a new iterator moved backward by \p count positions.
             *
             * The iterator is copied and moved backward \p count times using the
             * decrement operation. If the beginning of the list is exceeded, the
             * resulting iterator becomes invalid.
             *
             * \param count Number of positions to rewind
             *
             * \return A new iterator moved backward by \p count steps
             */
            ConstIterator operator-(difference_type count) const
            {
                Iterator it(*this);
                it.mValue -= count;

                return it;
            }

            /**
             * \brief Moves the iterator backward by a given offset
             *
             * Decrements the current iterator by \p count positions.
             *
             * \param count Number of positions to rewind
             *
             * \return A reference to this iterator after rewinding
             */
            ConstIterator& operator-=(difference_type count) const
            {
                mValue -= count;

                return *this;
            }

            /**
             * \brief Computes the distance between two iterators
             *
             * Returns the number of elements between \c this and \p other. The result is positive
             * if \c this comes after \p other, negative otherwise.
             *
             * \param other The iterator to compute the distance from
             *
             * \return The signed distance between the two iterators
             */
            difference_type operator-(const ConstIterator& other) const
            {
                return mValue - other.mValue;
            }

            /**
             * \brief Advances the iterator to the next element
             *
             * Moves the iterator to the next index in the Array. If the iterator is
             * already invalid (i.e., at the end), it remains invalid. The updated iterator
             * is returned, matching standard forward-iterator semantics.
             *
             * \return A reference to this iterator after incrementing
             */
            ConstIterator& operator++()
            {
                Advance();
                return *this;
            }

            /**
             * \brief Advances the iterator to the next index
             *
             * Returns a copy of the iterator before it was incremented, then moves this
             * iterator to the next index. This follows the usual semantics of the postfix
             * increment operator.
             *
             * \return A copy of the iterator prior to incrementing
             */
            ConstIterator operator++(int)
            {
                ConstIterator current(*this);
                Advance();

                return current;
            }

            /**
             * \brief Moves the iterator to the previous element
             *
             * Decrements the iterator by moving it to the previous index. If the iterator
             * is invalid or already at the beginning, the result is implementation-defined,
             * but generally the iterator becomes invalid. This operation is only valid if
             * the iterator type supports backward navigation.
             *
             * \return A reference to this iterator after decrementing
             */
            ConstIterator& operator--()
            {
                Rewind();
                return *this;
            }

            /**
             * \brief Moves the iterator to the previous element
             *
             * Returns a copy of the iterator before it was decremented, then moves this
             * iterator to the previous index. Follows standard postfix decrement semantics.
             *
             * \return A copy of the iterator prior to decrementing
             */
            ConstIterator operator--(int)
            {
                ConstIterator current(*this);
                Rewind();

                return current;
            }

            /**
             * \brief Provides read-only pointer access to the stored value
             *
             * This operator enables pointer-style access to the element referenced by the
             * iterator.
             *
             * Calling this operator on an invalid iterator (i.e., when the iterator does not
             * reference an index) results in undefined behavior.
             *
             * \return A pointer to the constant value stored in the current index
             */
            const E* operator->() const
            {
                return mValue;
            }

            /**
             * \brief Dereferences the iterator and returns a read-only reference to the value
             *
             * This operator provides access to the value stored in the index pointed to by the
             * iterator. Calling this operator on an invalid iterator (i.e., when \ref IsValid
             * returns false) results in undefined behavior.
             *
             * \return A constant reference to the value of the current index
             */
            const E& operator*() const
            {
                return *mValue;
            }

        private:

            const Array* mOwner;
            const E* mValue;
        };

        /**
         * \brief Default constructor
         *
         *  Creates a new empty instance of array
         */
        Array() :
            mSize(0),
            mCapacity(0),
            mData(nullptr)
        {
            /// Nothing
        }

        /**
         * \brief Constructor
         *
         * Creates a new instance of array with a provided allocator
         *
         * \param allocator The allocator to use to handle dynamic memory allocation
         */
        explicit Array(const ElementAllocatorType& allocator) :
            mSize(0),
            mCapacity(0),
            mData(nullptr),
            mAllocator(AllocatorUtils::CopyPropagateAllocator(allocator))
        {
            /// Nothing
        }

        /**
         * \brief Constructs the array with an initializer list
         *
         * \param values The initializer list of elements to initialize the array
         */
        Array(std::initializer_list<E> values) :
            mSize(0),
            mCapacity(0),
            mData(nullptr)
        {
            Append(values);
        }

        /**
         * \brief Constructs the array with an initial size
         *
         * Initializing elements are default constructed.
         *
         * \param initialSize Number of elements initially allocated
         * \param allocator The allocator to use to handle dynamic memory allocation
         */
        explicit Array(SizeType initialSize, const ElementAllocatorType& allocator = ElementAllocatorType()) :
            mSize(0),
            mCapacity(0),
            mData(nullptr),
            mAllocator(AllocatorUtils::CopyPropagateAllocator(allocator))
        {
            Resize(initialSize);
        }

        /**
         * \brief Constructs the array with an initial size, initializing elements with a given value
         *
         * \param initialSize Number of elements initially allocated
         * \param initialContent Value to initialize each element with
         * \param allocator The allocator to use to handle dynamic memory allocation
         */
        template <typename U, typename = std::enable_if_t<std::is_constructible_v<E, U>>>
        Array(SizeType initialSize, const U& initialContent, const ElementAllocatorType& allocator = ElementAllocatorType()) :
            mSize(0),
            mCapacity(0),
            mData(nullptr),
            mAllocator(AllocatorUtils::CopyPropagateAllocator(allocator))
        {
            Resize(initialSize, initialContent);
        }

        /**
         * \brief Constructs the array from a raw pointer and element count
         *
         * \param elements Pointer to the array of elements
         * \param elementCount Number of elements to copy
         * \param allocator The allocator to use to handle dynamic memory allocation
         */
        Array(const E* elements, SizeType elementCount, const ElementAllocatorType& allocator = ElementAllocatorType()) :
            mSize(0),
            mCapacity(0),
            mData(nullptr),
            mAllocator(AllocatorUtils::CopyPropagateAllocator(allocator))
        {
            Append(elements, elementCount);
        }

        /**
         * \brief Copy constructor
         *
         * \param other Array to copy from
         */
        Array(const Array& other) :
            mSize(0),
            mCapacity(0),
            mData(nullptr),
            mAllocator(AllocatorUtils::CopyPropagateAllocator(other.mAllocator))
        {
            if (!other.IsEmpty())
            {
                Allocate(other.GetSize());
                ObjectMemoryUtils::CopyRange(other.mSize, mData, other.mData);

                mSize = other.mSize;
            }
        }

        /**
         * \brief Move constructor
         *
         * \param other Array to move from
         */
        Array(Array&& other) noexcept :
            mSize(0),
            mCapacity(0),
            mData(nullptr),
            mAllocator(AllocatorUtils::MovePropagateAllocator(other.mAllocator))
        {
            if (!other.IsEmpty())
            {
                if constexpr (ElementAllocatorType::PropagateOnContainerMove)
                {
                    mSize = std::exchange(other.mSize, 0);
                    mCapacity = std::exchange(other.mCapacity, 0);
                    mData = std::exchange(other.mData, nullptr);
                }
                else
                {
                    Allocate(other.GetSize());
                    ObjectMemoryUtils::MoveRange(other.mSize, mData, other.mData);

                    mSize = other.mSize;
                    other.Clear();
                }
            }
        }

        /**
         * \brief Destructor. Releases allocated resources
         */
        ~Array()
        {
            Clear();
            Shrink();
        }

        /**
         * \brief Copy assignment operator
         *
         * \param other Array to copy from
         *
         * \return Reference to *this
         */
        Array& operator=(const Array& other)
        {
            if (this == &other)
                return *this;

            Clear();

            if constexpr (ElementAllocatorType::PropagateOnContainerCopy)
            {
                if constexpr (!ElementAllocatorType::AlwaysEqual)
                {
                    if (mAllocator != other.mAllocator)
                        Shrink();
                }

                mAllocator = other.mAllocator;
            }

            if (!other.IsEmpty())
            {
                Allocate(other.mSize);

                ObjectMemoryUtils::CopyRange(other.mSize, mData, other.mData);
                mSize = other.mSize;
            }

            return *this;
        }

        /**
         * \brief Move assignment operator
         *
         * \param other Array to move from
         *
         * \return Reference to *this
         */
        Array& operator=(Array&& other) noexcept
        {
            if (this == &other)
                return *this;

            Clear();

            if constexpr (ElementAllocatorType::PropagateOnContainerMove)
            {
                Shrink();

                mSize = std::exchange(other.mSize, 0);
                mCapacity = std::exchange(other.mCapacity, 0);
                mData = std::exchange(other.mData, nullptr);
                mAllocator = Move(other.mAllocator);
            }
            else
            {
                if constexpr (ElementAllocatorType::AlwaysEqual)
                {
                    mSize = std::exchange(other.mSize, 0);
                    mCapacity = std::exchange(other.mCapacity, 0);
                    mData = std::exchange(other.mData, nullptr);
                }
                else
                {
                    if (mAllocator == other.mAllocator)
                    {
                        mSize = std::exchange(other.mSize, 0);
                        mCapacity = std::exchange(other.mCapacity, 0);
                        mData = std::exchange(other.mData, nullptr);
                    }
                    else
                    {
                        Allocate(other.mSize);

                        ObjectMemoryUtils::MoveRange(other.mSize, GetData(), other.GetData());
                        mSize = other.mSize;

                        other.Clear();
                    }
                }
            }

            return *this;
        }

        /**
         * \brief Adds an element to the end of the array (copy)
         *
         * \param element Element to add
         */
        void Add(const E& element)
        {
            Emplace(element);
        }

        /**
         * \brief Adds an element to the end of the array (move)
         *
         * \param element Element to move and add
         */
        void Add(E&& element)
        {
            Emplace(Move(element));
        }

        /**
         * \brief Inserts an element at the specified index (copy)
         *
         * Elements from the index onward are shifted.
         *
         * \param index Position to insert at
         * \param element Element to insert
         */
        void AddAt(SizeType index, const E& element)
        {
            EmplaceAt(index, element);
        }

        /**
         * \brief Inserts an element at the specified index (move)
         *
         * Elements from the index onward are shifted.
         *
         * \param index Position to insert at
         * \param element Element to move and insert
         */
        void AddAt(SizeType index, E&& element)
        {
            EmplaceAt(index, Move(element));
        }

        /**
         * \brief Constructs an element in place at the end of the array
         *
         * \tparam TArgs Types of constructor arguments
         *
         * \param args Arguments forwarded to the element constructor
         */
        template <typename... TArgs>
        E& Emplace(TArgs&&... args)
        {
            E* availableElements = Allocate(1);

            ObjectMemoryUtils::Construct(availableElements, Forward<TArgs>(args)...);
            ++mSize;

            return availableElements[0];
        }

        /**
         * \brief Constructs an element in place at the specified index
         *
         * Elements from the index onward are shifted.
         *
         * \tparam TArgs Types of constructor arguments
         *
         * \param index Position to emplace at
         * \param args Arguments forwarded to the element constructor
         */
        template <typename... TArgs>
        E& EmplaceAt(SizeType index, TArgs&&... args)
        {
            if (index == mSize)
                return Emplace(Forward<TArgs>(args)...);

            CheckIndex(index);

            Allocate(1);

            ObjectMemoryUtils::MoveRange(mSize - index, mData + index + 1, mData + index);

            ElementType& element = mData[index];
            ObjectMemoryUtils::Construct(&element, Forward<TArgs>(args)...);
            ++mSize;

            return element;
        }

        /**
         * \brief Prepends elements from another array (copy)
         *
         * \param other Array to Prepend
         */
        template <typename TOtherElement, typename TOtherAllocator, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Prepend(const Array<TOtherElement, TOtherAllocator>& other)
        {
            if (other.IsEmpty())
                return;

            Prepend<TOtherElement, typename TOtherAllocator::SizeType>(other.GetData(), other.GetSize());
        }

        /**
         * \brief Prepends elements from an initializer list
         *
         * \param values Initializer list of elements to Prepend
         */
        template <typename TOtherElement, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Prepend(std::initializer_list<TOtherElement> values)
        {
            SizeType elementCount = static_cast<SizeType>(values.size());
            Reserve(elementCount);

            for (auto it = std::rbegin(values); it != std::rend(values); ++it)
                AddAt(0, *it);
        }

        /**
         * \brief Prepends elements from a raw pointer
         *
         * \param elements Pointer to the elements to Prepend
         * \param elementCount Number of elements to Prepend
         */
        template <typename TOtherElement, typename TOtherSizeType, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Prepend(const TOtherElement* elements, TOtherSizeType elementCount)
        {
            assert(elementCount <= std::numeric_limits<SizeType>::max());

            Allocate(elementCount);

            ObjectMemoryUtils::MoveRange(mSize, mData + elementCount, mData);
            ObjectMemoryUtils::CopyRange(elementCount, mData, elements);

            mSize += elementCount;
        }

        /**
         * \brief Inserts elements from another array at the specified index (copy)
         *
         * \param index Position to insert at
         * \param other Array to insert
         */
        template <typename TOtherElement, typename TOtherAllocator, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Insert(SizeType index, const Array<TOtherElement, TOtherAllocator>& other)
        {
            if (other.IsEmpty())
                return;

            Insert<TOtherElement, typename TOtherAllocator::SizeType>(index, other.GetData(), other.GetSize());
        }

        /**
         * \brief Inserts elements from an initializer list at the specified index
         *
         * \param index Position to insert at
         * \param values Initializer list of elements to insert
         */
        template <typename TOtherElement, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Insert(SizeType index, std::initializer_list<TOtherElement> values)
        {
            CheckIndex(index);

            SizeType elementCount = values.size();
            Allocate(elementCount);

            for (SizeType i = 0; i < elementCount; ++i)
                ObjectMemoryUtils::Construct(&mData[mSize + i], Move(mData[index + i]));

            ObjectMemoryUtils::DestroyRange(elementCount, mData + index);

            SizeType i = 0;
            for (auto it = values.begin(); it != values.end(); ++it)
            {
                ObjectMemoryUtils::Construct(&mData[index + i], Move(*it));
                ++i;
            }

            mSize += elementCount;
        }

        /**
         * \brief Inserts elements from a raw pointer at the specified index
         *
         * \param index Position to insert at
         * \param elements Pointer to the elements to insert
         * \param elementCount Number of elements to insert
         */
        template <typename TOtherElement, typename TOtherSizeType, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Insert(SizeType index, const TOtherElement* elements, TOtherSizeType elementCount)
        {
            /// TODO: add static assert on size type conversion

            CheckIndex(index);

            Allocate(elementCount);

            for (SizeType i = 0; i < elementCount; ++i)
                ObjectMemoryUtils::Construct(&mData[mSize + i], Move(mData[index + i]));

            ObjectMemoryUtils::DestroyRange(elementCount, mData + index);

            for (SizeType i = 0; i < elementCount; ++i)
                ObjectMemoryUtils::Construct(&mData[index + i], Move(elements[i]));

            mSize += elementCount;
        }

        /**
         * \brief Appends elements from another array (copy)
         *
         * \param other Array to append
         */
        template <typename TOtherElement, typename TOtherAllocator, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Append(const Array<TOtherElement, TOtherAllocator>& other)
        {
            if (other.IsEmpty())
                return;

            Append<TOtherElement, typename TOtherAllocator::SizeType>(other.GetData(), other.GetSize());
        }

        /**
         * \brief Appends elements from an initializer list
         *
         * \param values Initializer list of elements to append
         */
        void Append(std::initializer_list<E> values)
        {
            SizeType count = static_cast<SizeType>(values.size());
            Reserve(count);

            for (auto it = values.begin(); it != values.end(); ++it)
                Add(*it);
        }

        /**
         * \brief Appends elements from a raw pointer
         *
         * \param elements Pointer to the elements to append
         * \param elementCount Number of elements to append
         */
        template <typename TOtherElement, typename TOtherSizeType, typename = std::enable_if_t<std::is_constructible_v<ElementType, TOtherElement>>>
        void Append(const TOtherElement* elements, TOtherSizeType elementCount)
        {
            /// TODO: add static assert on size type conversion

            E* availableElements = Allocate(elementCount);

            for (SizeType i = 0; i < elementCount; ++i)
            {
                ObjectMemoryUtils::Construct(availableElements, elements[i]);
                ++availableElements;
            }

            mSize += elementCount;
        }

        /**
         * \brief Returns a reference to the element at the given index
         *
         * Throws if out of bounds.
         *
         * \param index Index of the element
         *
         * \return Reference to the element.
         */
        E& At(SizeType index)
        {
            CheckIndex(index);
            return UncheckedAt(index);
        }

        /**
         * \brief Returns a const reference to the element at the given index
         *
         * Throws if out of bounds.
         *
         * \param index Index of the element
         *
         * \return Const reference to the element
         */
        const E& At(SizeType index) const
        {
            CheckIndex(index);
            return UncheckedAt(index);
        }

        /**
         * \brief Returns an Optional reference to the element at the given index if valid
         *
         * \param index Index of the element
         *
         * \return Optional reference to the element or empty if out of bounds
         */
        Optional<E&> TryAt(SizeType index)
        {
            if (index >= mSize)
                return Optional<E&>::Empty();

            return Optional<E&>::Of(UncheckedAt(index));
        }

        /**
         * \brief Returns an Optional const reference to the element at the given index if valid
         *
         * \param index Index of the element
         *
         * \return Optional const reference or empty if out of bounds
         */
        Optional<const E&> TryAt(SizeType index) const
        {
            if (index >= mSize)
                return Optional<const E&>::Empty();

            return Optional<const E&>::Of(UncheckedAt(index));
        }

        /**
         * \brief Returns a reference to the first element
         *
         * Throws if empty.
         *
         * \return Reference to the first element
         */
        E& First()
        {
            if (Optional<E&> first = TryFirst(); !first.IsEmpty())
                return first.Get();

            ExceptionUtils::ThrowEmptyContainer();
        }

        /**
         * \brief Returns a const reference to the first element
         *
         * Throws if empty.
         *
         * \return Const reference to the first element
         */
        const E& First() const
        {
            if (Optional<const E&> first = TryFirst(); !first.IsEmpty())
                return first.Get();

            ExceptionUtils::ThrowEmptyContainer();
        }

        /**
         * \brief Returns an Optional reference to the first element if the array is not empty
         *
         * \return Optional reference or empty if empty
         */
        Optional<E&> TryFirst()
        {
            if (IsEmpty())
                return Optional<E&>::Empty();

            return Optional<E&>::Of(At(0));
        }

        /**
         * \brief Returns an Optional const reference to the first element if the array is not empty
         *
         * \return Optional const reference or empty if empty
         */
        Optional<const E&> TryFirst() const
        {
            if (IsEmpty())
                return Optional<const E&>::Empty();

            return Optional<const E&>::Of(At(0));
        }

        /**
         * \brief Returns a reference to the last element
         *
         * Throws if empty.
         *
         * \return Reference to the last element
         */
        E& Last()
        {
            if (Optional<E&> last = TryLast(); !last.IsEmpty())
                return last.Get();

            ExceptionUtils::ThrowEmptyContainer();
        }

        /**
         * \brief Returns a const reference to the last element
         *
         * Throws if empty.
         *
         * \return Const reference to the last element
         */
        const E& Last() const
        {
            if (Optional<const E&> last = TryLast(); !last.IsEmpty())
                return last.Get();

            ExceptionUtils::ThrowEmptyContainer();
        }

        /**
         * \brief Returns an Optional reference to the last element if the array is not empty
         *
         * \return Optional reference or empty if empty
         */
        Optional<E&> TryLast()
        {
            if (IsEmpty())
                return Optional<E&>::Empty();

            return Optional<E&>::Of(At(mSize - 1));
        }

        /**
         * \brief Returns an Optional const reference to the last element if the array is not empty
         *
         * \return Optional const reference or empty if empty
         */
        Optional<const E&> TryLast() const
        {
            if (IsEmpty())
                return Optional<const E&>::Empty();

            return Optional<const E&>::Of(At(mSize - 1));
        }

        /**
         * \brief Swaps the contents of this array with another
         *
         * \param other Array to swap with
         */
        void Swap(Array& other)
        {
            std::swap(mSize, other.mSize);
            std::swap(mCapacity, other.mCapacity);
            std::swap(mAllocator, other.mAllocator);
        }

        /**
         * \brief Swaps two elements in the array at the specified indices
         *
         * \param lhsIndex Index of the first element
         * \param rhsIndex Index of the second element
         */
        void Swap(SizeType lhsIndex, SizeType rhsIndex)
        {
            E* lhs = GetData() + lhsIndex;
            E* rhs = GetData() + rhsIndex;
            std::swap(*lhs, *rhs);
        }

        /**
         * \brief Checks if the array contains the specified element
         *
         * \param element Element to search for
         *
         * \return true if found, false otherwise
         */
        bool Contains(const E& element) const
        {
            return !FindIndex(element).IsEmpty();
        }

        /**
         * \brief Checks if any element satisfies the predicate
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to apply to the elements
         *
         * \return true if any element satisfies predicate, false otherwise
         */
        template <typename TPredicate>
        bool ContainsIf(TPredicate predicate) const
        {
            return !FindIndexIf(predicate).IsEmpty();
        }

        /**
         * \brief Checks if any element satisfies the predicate
         *
         * \tparam TPredicate
         *
         * \param predicate
         *
         * \return true if any element matches, false otherwise
         */
        template <typename TPredicate>
        bool AnyOf(TPredicate predicate) const
        {
            for (SizeType i = 0; i < mSize; ++i)
            {
                const ElementType& element = At(i);
                if (predicate(element))
                    return true;
            }

            return false;
        }

        /**
         * \brief Checks if all elements satisfy the predicate
         *
         * \tparam TPredicate
         *
         * \param predicate
         *
         * \return true if all elements match, false otherwise
         */
        template <typename TPredicate>
        bool AllOf(TPredicate predicate) const
        {
            for (SizeType i = 0; i < mSize; ++i)
            {
                const ElementType& element = At(i);
                if (!predicate(element))
                    return false;
            }

            return true;
        }

        /**
         * \brief Finds the index of the first occurrence of the element
         *
         * \param element Element to find
         * \param start The first index to start to search
         *
         * \return Optional index if found, empty otherwise
         */
        Optional<SizeType> FindIndex(const E& element, SizeType start = 0) const
        {
            assert(start <= mSize);

            for (SizeType i = start; i < mSize; ++i)
            {
                if (At(i) == element)
                    return Optional<SizeType>::Of(i);
            }

            return Optional<SizeType>::Empty();
        }

        /**
         * \brief Finds the index of the last occurrence of the element
         *
         * \param element Element to find
         *
         * \return Optional index if found, empty otherwise
         */
        Optional<SizeType> FindLastIndex(const E& element) const
        {
            for (SizeType i = mSize; i-- > 0;)
            {
                if (At(i) == element)
                    return Optional<SizeType>::Of(i);
            }

            return Optional<SizeType>::Empty();
        }

        /**
         * \brief Finds the index of the first occurrence of the element
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to apply
         * \param start The first index to start to search
         *
         * \return Optional index if found, empty otherwise
         */
        template <typename TPredicate>
        Optional<SizeType> FindIndexIf(TPredicate predicate, SizeType start = 0) const
        {
            assert(start <= mSize);

            for (SizeType i = start; i < mSize; ++i)
            {
                const E& element = At(i);
                if (predicate(element))
                    return Optional<SizeType>::Of(i);
            }

            return Optional<SizeType>::Empty();
        }

        /**
         * \brief Finds the index of the last occurrence of the element
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to apply
         *
         * \return Optional index if found, empty otherwise.
         */
        template <typename TPredicate>
        Optional<SizeType> FindLastIndexIf(TPredicate predicate) const
        {
            for (SizeType i = mSize; i-- > 0;)
            {
                const E& element = At(i);
                if (predicate(element))
                    return Optional<SizeType>::Of(i);
            }

            return Optional<SizeType>::Empty();
        }

        /**
         * \brief Finds the pointer to the first element satisfying a predicate
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to apply
         * \param start The first index to start to search
         *
         * \return Pointer to the element if found, nullptr otherwise
         */
        template <typename TPredicate>
        Optional<E&> FindIf(TPredicate predicate, SizeType start = 0)
        {
            assert(start <= mSize);

            for (SizeType i = start; i < mSize; ++i)
            {
                E& element = At(i);
                if (predicate(element))
                    return Optional<E&>::Of(element);
            }

            return Optional<E&>::Empty();
        }

        /**
         * \brief Finds the pointer to the first element satisfying a predicate
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to apply
         * \param start The first index to start to search
         *
         * \return Pointer to the element if found, nullptr otherwise
         */
        template <typename TPredicate>
        Optional<const E&> FindIf(TPredicate predicate, SizeType start = 0) const
        {
            assert(start <= mSize);

            for (SizeType i = start; i < mSize; ++i)
            {
                const E& element = At(i);
                if (predicate(element))
                    return Optional<const E&>::Of(element);
            }

            return Optional<const E&>::Empty();
        }

        /**
         * \brief Finds the pointer to the last element satisfying a predicate
         *
         * \tparam TPredicate Type of the predicate function
         * \param predicate Predicate to apply
         *
         * \return Pointer to an element if found, nullptr otherwise
         */
        template <typename TPredicate>
        Optional<E&> FindLastIf(TPredicate predicate)
        {
            for (SizeType i = mSize; i-- > 0;)
            {
                E& element = At(i);
                if (predicate(element))
                    return Optional<E&>::Of(element);
            }

            return Optional<E&>::Empty();
        }

        /**
         * \brief Finds the pointer to the last element satisfying a predicate
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to apply
         *
         * \return Pointer to the element if found, nullptr otherwise
         */
        template <typename TPredicate>
        Optional<const E&> FindLastIf(TPredicate predicate) const
        {
            for (SizeType i = mSize; i-- > 0;)
            {
                const E& element = At(i);
                if (predicate(element))
                    return Optional<const E&>::Of(element);
            }

            return Optional<const E&>::Empty();
        }

        /**
         * \brief Removes and returns the first element
         *
         * \return The removed element
         */
        E PopFirst()
        {
            CheckSize();

            E& first = mData[0];
            E firstElement = Move(first);

            ObjectMemoryUtils::Destroy(&first);
            ObjectMemoryUtils::MoveRange(mSize - 1, mData, mData + 1);
            Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, mSize - 1);

            --mSize;

            return firstElement;
        }

        /**
         * \brief Removes and returns the last element
         *
         * \return The removed element
         */
        E PopLast()
        {
            CheckSize();

            ElementType& last = mData[mSize - 1];
            ElementType lastElement = Move(last);

            ObjectMemoryUtils::Destroy(&last);
            Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, mSize - 1);

            --mSize;

            return lastElement;
        }

        /**
         * \brief Removes the element at the specified index
         *
         * \param index Index of the element to remove
         *
         * \return The removed element
         */
        E RemoveAt(SizeType index)
        {
            if (index == 0)
            {
                return PopFirst();
            }
            else if (index == mSize - 1)
            {
                return PopLast();
            }
            else
            {
                E removed = Move(At(index));
                for (SizeType i = index + 1; i < mSize; ++i)
                    At(i - 1) = Move(At(i));

                ObjectMemoryUtils::Destroy(&mData[mSize - 1]);
                Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, mSize - 1);

                --mSize;

                return removed;
            }
        }

        /**
         * \brief Removes all occurrences of the specified element
         *
         * \param toRemove Element to remove
         *
         * \return Number of elements removed
         */
        SizeType Remove(const E& toRemove)
        {
            SizeType removed = 0;
            FilterInPlace([&](const E& element) {
                const bool remove = element == toRemove;
                if (remove)
                    ++removed;

                return !remove;
            });

            return removed;
        }

        /**
         * \brief Removes every element satisfying a predicate
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to test elements
         *
         * \return Removed elements
         */
        template <typename TPredicate>
        Array RemoveIf(TPredicate predicate)
        {
            Array removed;
            removed.Reserve(mSize);
            FilterInPlace([&](E& element) {
                const bool remove = predicate(element);
                if (remove)
                    removed.Add(Move(element));

                return !remove;
            });

            return removed;
        }

        /**
         * \brief Returns a new array containing elements satisfying the predicate
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to test elements
         *
         * \return Filtered array
         */
        template <typename TPredicate>
        Array Filter(TPredicate predicate) const
        {
            Array results(*this);
            results.FilterInPlace(predicate);

            return results;
        }

        /**
         * \brief Filters the array in place, keeping only elements satisfying the predicate
         *
         * \tparam TPredicate Type of the predicate function
         *
         * \param predicate Predicate to test elements
         *
         * \return Reference to *this
         */
        template <typename TPredicate>
        Array& FilterInPlace(TPredicate predicate)
        {
            SizeType writeIndex = 0;
            ElementType* data = GetData();

            for (SizeType readIndex = 0; readIndex < mSize; ++readIndex)
            {
                ElementType& readElement = data[readIndex];
                ElementType& writeElement = data[writeIndex];

                if (predicate(readElement))
                {
                    if (writeIndex != readIndex)
                    {
                        ObjectMemoryUtils::Construct(&writeElement, Move(readElement));
                        ObjectMemoryUtils::Destroy(&readElement);
                    }
                    ++writeIndex;
                }
                else
                {
                    ObjectMemoryUtils::Destroy(&readElement);
                }
            }

            Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, writeIndex);
            mSize = writeIndex;

            return *this;
        }

        /**
         * \brief Applies a transformation function to each element and returns a new array
         *
         * \tparam TFunction Type of the transformer function
         *
         * \param transformer Function to apply to each element
         *
         * \return Transformed array
         */
        template <typename TFunction, typename TOtherAllocator = TAllocator>
        Array<typename FunctionTraits<TFunction>::Return, TOtherAllocator> Transform(TFunction transformer) const
        {
            using T = typename FunctionTraits<TFunction>::Return;
            static_assert(FunctionTraits<TFunction>::Arity <= 2, "Transform function takes only 0, 1 or 2 parameters");

            Array<T, TOtherAllocator> transformed;
            transformed.Reserve(mSize);
            for (SizeType i = 0; i < mSize; ++i)
            {
                const E& element = At(i);

                if constexpr (FunctionTraits<TFunction>::Arity == 0)
                {
                    T transformedElement = transformer();
                    transformed.Add(Move(transformedElement));
                }
                else if constexpr (FunctionTraits<TFunction>::Arity == 1)
                {
                    T transformedElement = transformer(element);
                    transformed.Add(Move(transformedElement));
                }
                else if constexpr (FunctionTraits<TFunction>::Arity == 2)
                {
                    T transformedElement = transformer(element, i);
                    transformed.Add(Move(transformedElement));
                }
            }

            return transformed;
        }

        /**
         * \brief Applies a transformation function to each element in place
         *
         * \tparam TFunction Type of the transformer function
         *
         * \param transformer Function to apply to each element
         *
         * \return Reference to *this
         */
        template <typename TFunction>
        Array& TransformInPlace(TFunction transformer)
        {
            for (SizeType i = 0; i < mSize; ++i)
            {
                E& element = At(i);
                element = transformer(element);
            }

            return *this;
        }

        /**
         * \brief Applies a function to all elements in the array
         *
         * \tparam TFunction Type of the function
         * \param function Function to apply to each element
         *
         * \note The iteration order is the same as the element order in the array.
         *
         * \warning The \p function should be read-only.
         *          Any insertion/deletion of an element will cause an unpredictable iteration behavior.
         */
        template <typename TFunction>
        void ForEach(TFunction function) const
        {
            static_assert(FunctionTraits<TFunction>::Arity <= 2, "Transform function takes only 0, 1 or 2 parameters");

            for (SizeType i = 0; i < mSize; ++i)
            {
                if constexpr (FunctionTraits<TFunction>::Arity == 0)
                {
                    function();
                }
                else if constexpr (FunctionTraits<TFunction>::Arity == 1)
                {
                    const E& element = At(i);
                    function(element);
                }
                else if constexpr (FunctionTraits<TFunction>::Arity == 2)
                {
                    const E& element = At(i);
                    function(element, i);
                }
            }
        }

        /**
         * \brief Applies a reduction operation to all elements in the array
         *
         * This method accumulates a value by successively applying a binary function
         * to each element of the array, starting from an initial value.
         *
         * \tparam T The type of the accumulated value (the result)
         * \tparam TFunction The type of the reduction function
         *         It must be callable with the signature:
         *         (T accumulated, const ElementType& current) -> T
         *
         * \param initialValue The starting value for the reduction process.
         * \param function A binary function that combines the accumulated value with each
         *        array element. It must return the updated accumulated value
         *
         * \return The final accumulated result after applying the reduction function to all elements
         *
         * \note The iteration order is the same as the element order in the array
         *
         * \warning The \p function should ideally be associative and side effect free to ensure predictable behavior
         *
         * \example
         * Array<int> array = {1, 2, 3, 4};
         * int sum = array.Reduce(0, [](int acc, int value) {
         *     return acc + value;
         * });
         * // sum == 10
         */
        template <typename T, typename TFunction>
        T Reduce(T initialValue, TFunction function) const
        {
            ForEach([&](const ElementType& element) {
                initialValue = function(Move(initialValue), element);
            });

            return initialValue;
        }

        /**
         * \brief Returns a reversed copy of the array
         *
         * \return New reversed array
         */
        Array Reverse() const
        {
            Array copy = *this;
            copy.ReverseInPlace();
            return copy;
        }

        /**
         * \brief Reverses the array in place
         *
         * \return Reference to *this
         */
        Array& ReverseInPlace()
        {
            const SizeType size = GetSize();
            if (size > 1)
            {
                const SizeType lastIndex = size - 1;
                for (SizeType i = 0; i < size / 2; ++i)
                    Swap(i, lastIndex - i);
            }

            return *this;
        }

        /**
         * \brief Creates a subarray containing a slice of the current array
         *
         * This method extracts a contiguous range of elements starting from
         * the specified index \p first to the end of the array
         * The resulting slice is stored in a new Array instance.
         *
         * \tparam E Type of elements stored in the array
         *
         * \param first The starting index of the slice. Must be within the bounds of the array
         *
         * \return A new Array<E> containing the selected subrange of elements
         *
         * \pre `first < mSize`
         *
         * \note The slice is a copy of the selected elements, not a view into the original array
         *       Modifying the returned Array will not affect the original
         *
         * \warning Asserts if the requested range exceeds the array size
         */
        Array<E> Slice(SizeType first) const
        {
            assert(first < mSize);
            return Slice(first, mSize - first);
        }

        /**
         * \brief Creates a subarray containing a slice of the current array
         *
         * This method extracts a contiguous range of elements starting from
         * the specified index \p first and spanning \p count elements.
         * The resulting slice is stored in a new Array instance.
         *
         * \tparam E Type of elements stored in the array
         *
         * \param first The starting index of the slice. Must be within the bounds of the array
         * \param count The number of elements to include in the slice
         *              The range [first, first + count) must be valid and not exceed the array size
         *
         * \return A new Array<E> containing the selected subrange of elements
         *
         * \pre `first + count <= mSize`
         *
         * \note The slice is a copy of the selected elements, not a view into the original array
         *       Modifying the returned Array will not affect the original
         *
         * \warning Asserts if the requested range exceeds the array size
         */
        Array<E> Slice(SizeType first, SizeType count) const
        {
            assert(first + count <= mSize);

            Array<E> slice;
            slice.Reserve(count);

            for (SizeType i = 0; i < count; ++i)
                slice.Add(UncheckedAt(first + i));

            return slice;
        }

        /**
         * \brief Creates a copy of the array and removes the \p first elements
         *
         * \param first
         *
         * \return New array with the prefix removed
         */
        Array Splice(SizeType first) const
        {
            Array sliced(*this);
            sliced.SpliceInPlace(first);

            return sliced;
        }

        /**
         * \brief Removes the \p first elements in place
         *
         * \param first
         *
         * \return Reference to *this
         */
        Array& SpliceInPlace(SizeType first)
        {
            return SpliceInPlace(first, mSize - first);
        }

        /**
         * \brief Creates a copy of the array and removes \p count elements from \p first
         *
         * \param first
         * \param count
         *
         * \return New array with the range removed
         */
        Array Splice(SizeType first, SizeType count) const
        {
            Array sliced(*this);
            sliced.SpliceInPlace(first, count);

            return sliced;
        }

        /**
         * \brief Removes \p count elements starting at \p first in place
         *
         * \param first
         * \param count
         *
         * \return Reference to *this
         */
        Array& SpliceInPlace(SizeType first, SizeType count)
        {
            CheckIndex(first + count - 1);

            const SizeType firstKept = first + count;

            ObjectMemoryUtils::DestroyRange(count, mData + first);
            ObjectMemoryUtils::MoveRange(mSize - firstKept, mData + first, mData + firstKept);
            Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, mSize - count);
            mSize -= count;

            return *this;
        }

        /**
         * \brief Resizes the array to the given size
         *
         * New elements are default constructed.
         * If the new size is lower than the current size, right most elements will be destroyed.
         *
         * \param size New size of the array
         */
        void Resize(SizeType size)
        {
            if (size > mSize)
            {
                SizeType allocateCount = size - mSize;
                E* availableElements = Allocate(allocateCount);
                ObjectMemoryUtils::ConstructRange(allocateCount, availableElements);

                mSize += allocateCount;
            }
            else if (size < mSize)
            {
                SizeType destroyCount = mSize - size;
                ObjectMemoryUtils::DestroyRange(destroyCount, GetData() + size);

                mSize -= destroyCount;
            }
        }

        /**
         * \brief Resizes the array to the given size
         *
         * New elements are constructed by copying \p element.
         *
         * \param size New size of the array
         * \param element Element to initialize new elements with
         */
        template <typename U, typename = std::enable_if_t<std::is_constructible_v<E, U>>>
        void Resize(SizeType size, const U& element)
        {
            if (size > mSize)
            {
                SizeType allocateCount = size - mSize;
                E* availableElements = Allocate(allocateCount);
                ObjectMemoryUtils::ConstructRange(allocateCount, availableElements, element);

                mSize += allocateCount;
            }
            else if (size < mSize)
            {
                SizeType destroyCount = mSize - size;
                ObjectMemoryUtils::DestroyRange(destroyCount, GetData() + size);

                mSize -= destroyCount;
            }
        }

        /**
         * \brief Ensures the array can contain at least \p size elements
         *
         * If the current size of the array is bigger or equal to \p size, the array remain unchanged.
         * Otherwise, it will allocate new elements to match \p size.
         * New elements are constructed by copying \p element.
         *
         * \param size Minimal size of the array
         *
         * \return true if the array size changed, false otherwise
         */
        bool EnsureSize(SizeType size)
        {
            assert(size > 0);

            if (size > mSize)
            {
                Resize(size);
                return true;
            }

            return false;
        }

        /**
         * \brief Ensures the array can contain at least \p size elements
         *
         * If the current size of the array is bigger or equal to \p size, the array remain unchanged.
         * Otherwise, it will allocate new elements to match \p size.
         * New elements are constructed by copying \p element.
         *
         * \param size Minimal size of the array
         * \param element Element to initialize new elements with
         *
         * \return true if the array size changed, false otherwise
         */
        template <typename U, typename = std::enable_if_t<std::is_constructible_v<E, U>>>
        bool EnsureSize(SizeType size, const U& element)
        {
            assert(size > 0);

            if (size > mSize)
            {
                Resize(size, element);
                return true;
            }

            return false;
        }

        /**
         * \brief Reserves additional capacity for at least the specified size
         *
         * \param capacity Capacity to reserve
         */
        void Reserve(SizeType capacity)
        {
            if (capacity <= mCapacity)
                return;

            SizeType nextCapacity = NextPowerOfTwo(capacity);
            ResizeAllocation(nextCapacity);

            mCapacity = nextCapacity;
        }

        /**
         * \brief Clears the array, removing all elements
         */
        void Clear()
        {
            if (mSize > 0)
            {
                ObjectMemoryUtils::DestroyRange(mSize, mData);
                Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, mCapacity);
            }

            mSize = 0;
        }

        /**
         * \brief Shrinks capacity to fit the current size.
         */
        void Shrink()
        {
            ResizeAllocation(mSize);
        }

        /**
         * \brief Get an Iterator on the first element of the array
         *
         * If the array is empty, this Iterator will be invalid.
         *
         * \return The Iterator
         */
        Iterator GetIterator()
        {
            return Iterator(*this, 0);
        }

        /**
         * \brief Get a ConstIterator on the first element of the array
         *
         * If the array is empty, this Iterator will be invalid.
         *
         * \return The ConstIterator
         */
        ConstIterator GetIterator() const
        {
            return ConstIterator(*this, 0);
        }

        /**
         * \brief Get an Iterator on the last element of the array
         *
         * If the array is empty, this Iterator will be invalid.
         *
         * \return The Iterator
         */
        Iterator GetLastIterator()
        {
            return Iterator(*this, GetSize() - 1);
        }

        /**
         * \brief Get a ConstIterator on the last element of the array
         *
         * If the array is empty, this Iterator will be invalid.
         *
         * \return The ConstIterator
         */
        ConstIterator GetLastIterator() const
        {
            return ConstIterator(*this, GetSize() - 1);
        }

        /**
         * \brief Get an Iterator on the element following the last element of the array
         *
         * This iterator is a placeholder and should not be accessed.
         *
         * \return The Iterator
         */
        Iterator GetEndIterator()
        {
            return Iterator(*this, GetSize());
        }

        /**
         * \brief Get an ConstIterator on the element following the last element of the array
         *
         * This iterator is a placeholder and should not be accessed.
         *
         * \return The ConstIterator
         */
        ConstIterator GetEndIterator() const
        {
            return ConstIterator(*this, GetSize());
        }

        /**
         * \brief Returns the number of elements in the array
         *
         * \return Number of elements
         */
        SizeType GetSize() const
        {
            return mSize;
        }

        /**
         * \brief Returns the current capacity of the array
         *
         * \return Capacity
         */
        SizeType GetCapacity() const
        {
            return mCapacity;
        }

        /**
         * \brief Checks if the array is empty
         *
         * \return true if empty, false otherwise
         */
        bool IsEmpty() const
        {
            return mSize == 0;
        }

        /**
         * \brief Returns a pointer to the underlying data
         *
         * \return Pointer to data
         */
        E* GetData()
        {
            return mData;
        }

        /**
         * \brief Returns a const pointer to the underlying data
         *
         * \return Const pointer to data
         */
        const E* GetData() const
        {
            return mData;
        }

        /**
         * \brief Equality comparison
         *
         * \param other Array to compare with
         *
         * \return true if equal, false otherwise
         */
        bool operator==(const Array& other) const
        {
            if (this == &other)
                return true;

            if (mSize != other.GetSize())
                return false;

            for (SizeType i = 0; i < mSize; ++i)
            {
                if (At(i) != other.At(i))
                    return false;
            }

            return true;
        }

        /**
         * \brief Inequality comparison
         *
         * \param other Array to compare with
         *
         * \return true if different, false otherwise
         */
        bool operator!=(const Array& other) const
        {
            return !(*this == other);
        }

        /**
         * \brief Unchecked element access (non-const)
         *
         * \param index Index of the element
         *
         * \return Reference to the element
         */
        E& operator[](SizeType index)
        {
            return UncheckedAt(index);
        }

        /**
         * \brief Unchecked element access (const)
         *
         * \param index Index of the element
         *
         * \return Const reference to the element
         */
        const E& operator[](SizeType index) const
        {
            return UncheckedAt(index);
        }

    protected:

        /**
         * \brief Unchecked element access (non-const)
         *
         * \param index Index of the element
         *
         * \return Reference to the element
         */
        E& UncheckedAt(SizeType index)
        {
            E* element = GetData() + index;
            return *element;
        }

        /**
         * \brief Unchecked element access (const)
         *
         * \param index Index of the element
         *
         * \return Const reference to the element
         */
        const E& UncheckedAt(SizeType index) const
        {
            const E* element = GetData() + index;
            return *element;
        }

    private:

        /**
         * \brief Throws if this array is empty
         */
        void CheckSize() const
        {
            if (mSize == 0)
                ExceptionUtils::ThrowEmptyContainer();
        }

        /**
         * \brief Throws if \p index is out of range
         *
         * \param index Index in array to check
         */
        void CheckIndex(SizeType index) const
        {
            CheckSize();

            if (index >= mSize)
                ExceptionUtils::ThrowOutOfRange(index, mSize);
        }

        /**
         * \brief Allocate memory to fit at least \p count elements
         *
         * \param count The number of new elements that should fit in the Array
         *
         * \return A pointer to the first element available
         */
        E* Allocate(SizeType count)
        {
            SizeType nextCapacity = NextPowerOfTwo(mSize + count);
            if (nextCapacity > mCapacity)
                ResizeAllocation(nextCapacity);

            Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, mSize + count);
            return mData + mSize;
        }

        /**
         * \brief Reallocates storage to the requested capacity
         *
         * \param nextCapacity The new capacity of the array
         */
        void ResizeAllocation(SizeType nextCapacity)
        {
            assert(nextCapacity >= mSize);

            E* data = nullptr;
            if (nextCapacity)
            {
                data = mAllocator.Allocate(nextCapacity);
                if (mData)
                    ObjectMemoryUtils::MoveRange(mSize, data, mData);

                Asan::AnnotateContiguousContainer(data, nextCapacity, nextCapacity, mSize);
            }

            if (mData)
            {
                Asan::AnnotateContiguousContainer(mData, mCapacity, mSize, mCapacity);
                mAllocator.Deallocate(mData);
            }

            mData = data;
            mCapacity = nextCapacity;
        }

        SizeType mSize;
        SizeType mCapacity;
        E* mData;
        ElementAllocatorType mAllocator;
    };

    template <typename E, typename TAllocator>
    typename Array<E, TAllocator>::Iterator begin(Array<E, TAllocator>& array)
    {
        return array.GetIterator();
    }

    template <typename E, typename TAllocator>
    typename Array<E, TAllocator>::ConstIterator begin(const Array<E, TAllocator>& array)
    {
        return array.GetIterator();
    }

    template <typename E, typename TAllocator>
    typename Array<E, TAllocator>::Iterator end(Array<E, TAllocator>& array)
    {
        return array.GetEndIterator();
    }

    template <typename E, typename TAllocator>
    typename Array<E, TAllocator>::ConstIterator end(const Array<E, TAllocator>& array)
    {
        return array.GetEndIterator();
    }

    template <typename E>
    using LargeArray = Array<E, LargeHeapAllocator>;
}

#endif // COCKTAILENGINE_CORE_ARRAY_HPP
