#ifndef CHIPS_HPP
#define CHIPS_HPP

#include <vector>
#include <numeric>
#include <stdexcept>
#include <cstddef>
#include <functional>
#include <type_traits>
#include <algorithm>
#include <random>
#include <variant>
#include <ostream>
#include <fstream>
#include <cctype>
#include <string>
#include <initializer_list>
#include <sstream>
#include <mutex>
#include <math.h>
#include <map>
#include <set>
#include <regex>
#include <charconv>
#include <filesystem>

class chips_any;

struct chips_diag
{
    static const char *const source_file;

    struct source_segment
    {
        int first_line;
        const char *path;
    };
    static const source_segment source_segments[];
    static const std::size_t source_segment_count;

    static const source_segment *segment_of(int line) noexcept
    {
        const source_segment *found = nullptr;
        for (std::size_t i = 0; i < source_segment_count; ++i)
            if (source_segments[i].first_line <= line)
                found = &source_segments[i];
        return found;
    }

    static inline thread_local int current_line = 0;
    static inline thread_local int current_column = 0;

    static void at(int line, int column) noexcept
    {
        current_line = line;
        current_column = column;
    }

    struct function_scope
    {
        int previous_line;
        int previous_column;
        function_scope() noexcept : previous_line(current_line), previous_column(current_column) {}
        ~function_scope()
        {
            current_line = previous_line;
            current_column = previous_column;
        }
        function_scope(const function_scope &) = delete;
        function_scope &operator=(const function_scope &) = delete;
    };

    static std::string format_shape(const std::vector<int> &shape)
    {
        std::string out = "{";
        for (std::size_t i = 0; i < shape.size(); ++i)
            out += (i ? ", " : "") + std::to_string(shape[i]);
        return out + "}";
    }

    static std::string statement_text(const char *path, int line, int column)
    {
        std::ifstream in(path);
        if (!in)
            return std::string();

        std::string text;
        for (int i = 0; i < line; ++i)
            if (!std::getline(in, text))
                return std::string();

        if (column < 1 || static_cast<std::size_t>(column) > text.size())
            return std::string();
        text = text.substr(static_cast<std::size_t>(column - 1));

        const std::size_t comment = text.find("//");
        if (comment != std::string::npos)
            text = text.substr(0, comment);
        const std::size_t brace = text.find('{');
        if (brace != std::string::npos)
            text = text.substr(0, brace);
        while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
            text.pop_back();
        return text;
    }

    static std::string context()
    {
        if (current_line <= 0)
            return std::string();
        const source_segment *segment = segment_of(current_line);
        const char *path = segment ? segment->path : source_file;
        const int line = segment ? current_line - segment->first_line + 1 : current_line;
        std::string out = std::string("\n    at ") + path + ":" +
                          std::to_string(line) + ":" + std::to_string(current_column);
        const std::string text = statement_text(path, line, current_column);
        if (!text.empty())
            out += ": " + text;
        return out;
    }

    [[noreturn]] static void shape_mismatch(const std::string &what, const std::vector<int> &lhs, const std::vector<int> &rhs)
    {
        throw std::invalid_argument(what + " : shape mismatch between lhs " + format_shape(lhs) +
                                    " and rhs " + format_shape(rhs) + context());
    }

    [[noreturn]] static void error(const std::string &what)
    {
        throw std::invalid_argument(what + context());
    }
};


/**
 * @brief Multi‑dimensional container that stores its data linearly.
 */
template <typename T>
class chips
{
    static_assert(std::is_same_v<T, int> ||
                      std::is_same_v<T, bool> ||
                      std::is_same_v<T, double>,
                  "chips<T> only supports T = int, bool or double");

public:
    using value_type = T;

    /*--------------------------  ctors  --------------------------*/
    chips() = default;
    chips(const chips &) = default;
    chips(chips &&) noexcept = default;

    explicit chips(const std::vector<int> &shape,
                   const std::vector<T> &flatdata_ = {})
        : dimensions_(static_cast<int>(shape.size())),
          shape_(shape),
          data_(flatdata_),
          age_(0)
    {
        const std::size_t needed = total_size();
        if (!data_.empty() && data_.size() != needed)
        {
            throw std::invalid_argument(
                "flatdata_ size does not match product of shape");
        }
        if (data_.empty())
            data_.resize(needed);
    }

    template <typename... Dims,
              typename = std::enable_if_t<
                  std::conjunction_v<std::is_integral<Dims>...>>>
    explicit chips(Dims... dims)
        : chips(std::vector<int>{static_cast<int>(dims)...})
    {
    }

    /*--------------------------  accessors  --------------------------*/
    int dimensions() const noexcept { return dimensions_; }
    const std::vector<int> &shape() const noexcept { return shape_; }
    const std::vector<T> &data() const noexcept { return data_; }
    std::vector<T> &data() noexcept { return data_; }
    bool absent_{false};

    bool absent() const noexcept { return absent_; }

    int age() const noexcept { return ((stopFlag || absent_) && age_ == 0) ? 1 : age_; }

    void tick() noexcept { ++age_; }

    void reset() noexcept { age_ = 0; }

    /*--------------------------  age check   --------------------------*/

    chips<bool> is_fresh() const
    {
        std::vector<int> fresh_shape{1};
        std::vector<bool> freshdata_{age() == 0};
        return chips<bool>(std::move(fresh_shape), std::move(freshdata_));
    }

    /*--------------------------  assignment   --------------------------*/

    chips &operator=(const chips &rhs)
    {
        if (this == &rhs)
            return *this;

        if (shape_.empty())
        {
            dimensions_ = rhs.dimensions_;
            shape_ = rhs.shape_;
        }
        else if (rhs.absent_ && !shape_.empty() && shape_ != rhs.shape_)
        {
            std::fill(data_.begin(), data_.end(), T{});
            absent_ = true;
            stopFlag = false;
            return *this;
        }
        else if (shape_ != rhs.shape_)
        {
            chips_diag::shape_mismatch("chips::operator=", shape_, rhs.shape_);
        }

        data_ = rhs.data_;
        stopFlag = rhs.stopFlag;
        absent_ = rhs.absent_;

        age_ = 0;

        return *this;
    }

    /*--------------------------  chips_any interop  --------------------------*/
    // Definitions are out-of-line, after chips_any is fully declared below.
    explicit chips(const chips_any &rhs);
    chips &operator=(const chips_any &rhs);

    template <typename U = T,
              typename = std::enable_if_t<
                  (std::is_same_v<U, int> && std::is_same_v<T, int>) ||
                  (std::is_same_v<U, double> && std::is_same_v<T, double>) ||
                  (std::is_same_v<U, bool> && std::is_same_v<T, bool>)>>
    chips &operator=(U scalar)
    {
        // shape becomes a single element {1}
        shape_ = std::vector<int>{1};
        dimensions_ = 1;

        data_.clear();
        data_.push_back(static_cast<T>(scalar));
        stopFlag = false;
        absent_ = false;
        age_ = 0;
        return *this;
    }

    template <typename U = T,
              typename = std::enable_if_t<
                  (std::is_same_v<U, int> && std::is_same_v<T, int>) ||
                  (std::is_same_v<U, double> && std::is_same_v<T, double>) ||
                  (std::is_same_v<U, bool> && std::is_same_v<T, bool>)>>
    chips(U scalar)
        : dimensions_(1),
          shape_{1},
          data_{static_cast<T>(scalar)},
          age_(0)
    {}

    /*--------------------------  numeric cast  --------------------------*/

    template <typename U,
              typename = std::enable_if_t<
                  (std::is_same_v<T, int> && std::is_same_v<U, double>) ||
                  (std::is_same_v<T, double> && std::is_same_v<U, int>)>>
    explicit chips(const chips<U> &other)
        : dimensions_(other.dimensions()),
          shape_(other.shape()),
          age_(other.age())
    {
        data_.reserve(other.data().size());
        for (const U &v : other.data())
            data_.push_back(static_cast<T>(v));
        stopFlag = other.stopFlag;
        absent_ = other.absent();
    }

    chips<T> to_chips() const { return *this; }

    void reset_to(const chips &rhs)
    {
        dimensions_ = rhs.dimensions_;
        shape_ = rhs.shape_;
        data_ = rhs.data_;
        stopFlag = rhs.stopFlag;
        absent_ = rhs.absent_;
        age_ = 0;
    }

    /*--------------------------  element access  --------------------------*/
    T &operator()(const std::vector<int> &indices)
    {
        if (absent_)
            return data_.at(0);
        return data_.at(linear_index(indices));
    }
    T operator()(const std::vector<int> &indices) const
    {
        if (absent_)
            return T{};
        return data_.at(linear_index(indices));
    }

    /*--------------------------  slice operator  --------------------------*/

private:
    std::size_t linear_index(const std::vector<int> &indices) const
    {
        if (static_cast<int>(indices.size()) != dimensions_)
            throw std::out_of_range("Incorrect number of indices");

        std::size_t idx = 0;
        std::size_t stride = 1;
        for (int d = dimensions_ - 1; d >= 0; --d)
        {
            int i = indices[d];
            int dim = shape_[d];
            if (i < 0 || i >= dim)
                throw std::out_of_range("Index out of bounds");
            idx += static_cast<std::size_t>(i) * stride;
            stride *= static_cast<std::size_t>(dim);
        }
        return idx;
    }

    class slice_proxy {
        chips*                parent_;
        std::vector<int>      fixed_;

        std::size_t linear_index_in_parent(std::size_t pos) const {
            std::vector<int> idx = fixed_;
            std::size_t stride = 1;
            for (int d = static_cast<int>(parent_->dimensions_) - 1;
                 d >= static_cast<int>(fixed_.size()); --d) {
                int cur = static_cast<int>((pos / stride) % parent_->shape_[d]);
                idx.push_back(cur);
                stride *= static_cast<std::size_t>(parent_->shape_[d]);
            }
            return parent_->linear_index(idx);
        }

    public:
        explicit slice_proxy(chips* p, const chips<int>& c)
            : parent_(p) {
            fixed_.push_back(static_cast<int>(c.data()[0]));
        }

        slice_proxy operator[](const chips<int>& c) const {
            slice_proxy nxt(*this);
            nxt.fixed_.push_back(static_cast<int>(c.data()[0]));
            return nxt;
        }

        chips<T> materialize() const { return *this; }

        operator chips<T>() const {
            if (parent_->absent_)
                return *parent_;
            if (fixed_.size() > static_cast<std::size_t>(parent_->dimensions_))
                throw std::out_of_range("Too many coordinates");
            std::vector<int> full_idx = fixed_;
            full_idx.resize(parent_->dimensions_, 0);
            std::size_t start = parent_->linear_index(full_idx);
            std::vector<int> sub_shape(parent_->shape_.begin() + fixed_.size(),
                                       parent_->shape_.end());
            std::size_t sub_len = sub_shape.empty()
                ? 1
                : std::accumulate(sub_shape.begin(), sub_shape.end(),
                                  std::size_t{1}, std::multiplies<std::size_t>());
            std::vector<T> sub_data(parent_->data_.begin() + static_cast<std::ptrdiff_t>(start),
                                    parent_->data_.begin() + static_cast<std::ptrdiff_t>(start + sub_len));
            if (sub_shape.empty())
                sub_shape.push_back(1);
            return chips<T>(std::move(sub_shape), std::move(sub_data));
        }

        // Explicit equivalent of the implicit conversion above, for contexts
        // (auto deduction, template argument deduction) where the implicit
        // conversion operator is not considered by the compiler.
        chips<T> to_chips() const {
            return static_cast<chips<T>>(*this);
        }

        slice_proxy(const slice_proxy &) = default;

        slice_proxy &operator=(const slice_proxy &rhs) {
            return *this = rhs.to_chips();
        }

        slice_proxy &operator=(const chips<T> &value) {
            if (fixed_.size() > static_cast<std::size_t>(parent_->dimensions_))
                throw std::out_of_range("Too many coordinates");
            std::vector<int> full_idx = fixed_;
            full_idx.resize(static_cast<std::size_t>(parent_->dimensions_), 0);
            std::size_t start = parent_->linear_index(full_idx);
            std::size_t sub_len = 1;
            for (std::size_t d = fixed_.size(); d < static_cast<std::size_t>(parent_->dimensions_); ++d)
                sub_len *= static_cast<std::size_t>(parent_->shape_[d]);
            if (value.absent() && value.data().size() != sub_len)
            {
                std::fill(parent_->data_.begin() + static_cast<std::ptrdiff_t>(start),
                          parent_->data_.begin() + static_cast<std::ptrdiff_t>(start + sub_len), T{});
                parent_->age_ = 0;
                return *this;
            }
            if (value.data().size() != sub_len)
                chips_diag::error("slice assignment : shape mismatch, " + std::to_string(sub_len) +
                                  " element(s) expected, " + std::to_string(value.data().size()) + " given");
            std::copy(value.data().begin(), value.data().end(),
                      parent_->data_.begin() + static_cast<std::ptrdiff_t>(start));
            parent_->age_ = 0;
            return *this;
        }

        slice_proxy &operator=(const chips_any &value);

        class iterator {
            const slice_proxy* owner_;
            std::size_t        pos_;
        public:
            using iterator_category = std::random_access_iterator_tag;
            using value_type        = T;
            using difference_type   = std::ptrdiff_t;
            using pointer           = T*;
            using reference         = T&;

            iterator(const slice_proxy* o, std::size_t p) : owner_(o), pos_(p) {}

            reference operator*() const {
                std::size_t lin = owner_->linear_index_in_parent(pos_);
                return const_cast<T&>(owner_->parent_->data_[lin]);
            }
            pointer operator->() const { return &**this; }

            iterator& operator++() { ++pos_; return *this; }
            iterator  operator++(int) { iterator tmp=*this; ++(*this); return tmp; }
            iterator& operator--() { --pos_; return *this; }
            iterator  operator--(int) { iterator tmp=*this; --(*this); return tmp; }
            iterator& operator+=(difference_type n){ pos_+=n; return *this; }
            iterator  operator+ (difference_type n) const { return iterator(*this)+=n; }
            iterator& operator-=(difference_type n){ pos_-=n; return *this; }
            iterator  operator- (difference_type n) const { return iterator(*this)-=n; }
            difference_type operator-(const iterator& o) const {
                return static_cast<difference_type>(pos_) - static_cast<difference_type>(o.pos_);
            }
            bool operator==(const iterator& o) const { return pos_==o.pos_; }
            bool operator!=(const iterator& o) const { return !(*this==o); }
            bool operator<(const iterator& o) const { return pos_<o.pos_; }
            bool operator>(const iterator& o) const { return pos_>o.pos_; }
            bool operator<=(const iterator& o) const { return pos_<=o.pos_; }
            bool operator>=(const iterator& o) const { return pos_>=o.pos_; }
        };

        iterator begin() const {
            std::size_t len = 1;
            for (std::size_t i = fixed_.size(); i < parent_->dimensions_; ++i)
                len *= static_cast<std::size_t>(parent_->shape_[i]);
            return iterator(this, 0);
        }

        iterator end() const {
            std::size_t len = 1;
            for (std::size_t i = fixed_.size(); i < parent_->dimensions_; ++i)
                len *= static_cast<std::size_t>(parent_->shape_[i]);
            return iterator(this, len);
        }
    };

public:
    slice_proxy operator[](const chips<int>& coord) {
        return slice_proxy(this, coord);
    }

    chips<T> operator[](const chips<int>& coord) const {
        if (absent_)
            return *this;
        std::vector<int> idx{ static_cast<int>(coord.data()[0]) };
        idx.resize(dimensions_, 0);
        std::size_t start = linear_index(idx);
        std::vector<int> sub_shape(shape_.begin() + 1, shape_.end());
        std::size_t sub_len = sub_shape.empty()
            ? 1
            : std::accumulate(sub_shape.begin(), sub_shape.end(),
                              std::size_t{1}, std::multiplies<std::size_t>());
        std::vector<T> sub_data(data_.begin() + static_cast<std::ptrdiff_t>(start),
                                data_.begin() + static_cast<std::ptrdiff_t>(start + sub_len));
        if (sub_shape.empty())
            sub_shape.push_back(1);
        return chips<T>(std::move(sub_shape), std::move(sub_data));
    }

    class slice_iterator {
        chips* parent_;
        std::size_t idx_;

    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type        = chips;
        using difference_type   = std::ptrdiff_t;
        using pointer           = void;
        using reference         = chips;

        slice_iterator(chips* parent, std::size_t idx)
            : parent_(parent), idx_(idx) {}
        
        slice_iterator& operator++() {
            ++idx_;
            return *this;
        }
        
        slice_iterator operator++(int) {
            slice_iterator tmp = *this;
            ++(*this);
            return tmp;
        }

        
        bool operator==(const slice_iterator& other) const {
            return parent_ == other.parent_ && idx_ == other.idx_;
        }
        bool operator!=(const slice_iterator& other) const {
            return !(*this == other);
        }

        
        chips operator*() const {
            return static_cast<const chips&>(*parent_)[chips<int>{static_cast<int>(idx_)}];
        }
    };
    
    class const_slice_iterator {
        const chips* parent_;
        std::size_t idx_;

    public:
        using iterator_category = std::forward_iterator_tag;
        using value_type        = chips;
        using difference_type   = std::ptrdiff_t;
        using pointer           = void;
        using reference         = chips;

        const_slice_iterator(const chips* parent, std::size_t idx)
            : parent_(parent), idx_(idx) {}

        const_slice_iterator& operator++() { ++idx_; return *this; }
        const_slice_iterator operator++(int) {
            const_slice_iterator tmp = *this; ++(*this); return tmp;
        }
        bool operator==(const const_slice_iterator& o) const {
            return parent_ == o.parent_ && idx_ == o.idx_;
        }
        bool operator!=(const const_slice_iterator& o) const { return !(*this == o); }

        chips operator*() const {
            return static_cast<const chips&>(*parent_)[chips<int>{static_cast<int>(idx_)}];
        }
    };

    slice_iterator begin() {
        return slice_iterator(this, 0);
    }
    slice_iterator end() {
        // nombre de slices = taille de la première dimension
        return slice_iterator(this, static_cast<std::size_t>(shape_.front()));
    }

    const_slice_iterator begin() const {
        return const_slice_iterator(this, 0);
    }
    const_slice_iterator end() const {
        return const_slice_iterator(this, static_cast<std::size_t>(shape_.front()));
    }

    const_slice_iterator cbegin() const { return begin(); }
    const_slice_iterator cend()   const { return end();   }

    /*---------------------  bool interpretable  ---------------------*/

    template <typename U = T,
              std::enable_if_t<std::is_same_v<U, bool>, int> = 0>
    explicit operator bool() const
    {
        if (shape_.size() == 1 && shape_[0] == 1)
        {
            return data_.empty() ? false : data_[0];
        }

        return std::all_of(data_.begin(), data_.end(),
                           [](bool v)
                           { return v; });
        // may be used with "any" instead of "all"
    }

    /*--------------------------  unary operators  --------------------------*/
    template <typename U = T,
              typename = std::enable_if_t<
                  std::is_same_v<U, int> || std::is_same_v<U, double>>>
    chips<T> operator-() const
    {
        chips<T> res(shape_);
        res.stopFlag = stopFlag;
        if (!res.stopFlag)
        {
            std::transform(data_.begin(), data_.end(), res.data().begin(),
                           [](const T &v) { return -v; });
        }
        return res;
    }

    template <typename U = T,
              typename = std::enable_if_t<std::is_same_v<U, bool>>>
    chips<bool> operator!() const
    {
        chips<bool> res(shape_);
        res.stopFlag = stopFlag;
        if (!res.stopFlag)
        {
            std::transform(data_.begin(), data_.end(), res.data().begin(),
                           [](bool v) { return !v; });
        }
        return res;
    }

    /*--------------------------  utilities  --------------------------*/
    std::size_t total_size() const noexcept
    {
        if (shape_.empty())
            return 0;
        return std::accumulate(shape_.begin(),
                               shape_.end(),
                               std::size_t{1},
                               std::multiplies<std::size_t>());
    }

    chips<int> size() const noexcept
    {
        if (shape_.empty())
            return 0;
        return chips<int>{shape_[0]};
    }

private:

    int dimensions_{0};
    std::vector<int> shape_;
    std::vector<T> data_;
    int age_{0};

public:
    bool stopFlag{false};

private:

    /*--------------------------------------------------------------------
     *  Friends – element‑wise operators (only same‑type operands)
     *--------------------------------------------------------------------*/
    // Arithmetic operators – enabled for int and double only
    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<U>>
    operator+(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<U>>
    operator-(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<U>>
    operator*(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<U>>
    operator/(const chips<U> &lhs, const chips<U> &rhs);

    // mod operator only for integers
    friend chips<int> operator%(const chips<int> &lhs, const chips<int> &rhs);

    // Logical operators – only for bool
    template <typename U>
    friend std::enable_if_t<std::is_same_v<U, bool>, chips<bool>>
    operator&&(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<std::is_same_v<U, bool>, chips<bool>>
    operator||(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<std::is_same_v<U, bool>, chips<bool>>
    operator^(const chips<U> &lhs, const chips<U> &rhs); // xor

    // Comparison operators – return chips<bool>, defined for int and double
    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double> || std::is_same_v<U, bool>),
        chips<bool>>
    operator==(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double> || std::is_same_v<U, bool>),
        chips<bool>>
    operator!=(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<bool>>
    operator<(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<bool>>
    operator<=(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<bool>>
    operator>(const chips<U> &lhs, const chips<U> &rhs);

    template <typename U>
    friend std::enable_if_t<
        (std::is_same_v<U, int> || std::is_same_v<U, double>),
        chips<bool>>
    operator>=(const chips<U> &lhs, const chips<U> &rhs);
};

template <typename T>
chips<T> chips_conform(const chips<T> &c, const chips<T> &other)
{
    if (!c.absent() || other.absent() || c.shape() == other.shape())
        return c;
    chips<T> res(other.shape());
    std::fill(res.data().begin(), res.data().end(), T{});
    return res;
}

/*=====================================================================
 *  Implementation of friend operators
 *=====================================================================*/

/*-----------------------  arithmetic (int / double)  -----------------------*/
template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<U>>
operator+(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator+", l.shape(), r.shape());
    chips<U> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::plus<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<U>>
operator-(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator-", l.shape(), r.shape());
    chips<U> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::minus<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<U>>
operator*(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator*", l.shape(), r.shape());
    chips<U> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::multiplies<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<U>>
operator/(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator/", l.shape(), r.shape());
    chips<U> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       [](U a, U b)
                       {
                           if (b == U{0})
                               throw std::domain_error("division by zero in chips operator/");
                           return a / b;
                       });
    }
    return res;
}

/*-----------------------  modulo (int only)  ---------------------*/
inline chips<int> operator%(const chips<int> &lhs, const chips<int> &rhs)
{
    const chips<int> l = chips_conform(lhs, rhs);
    const chips<int> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator%", l.shape(), r.shape());
    chips<int> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       [](int a, int b)
                       {
                           if (b == 0)
                               throw std::domain_error("modulo by zero in chips operator%");
                           return a%b;
                       });
    }
    return res;
}

/*-----------------------  logical (bool)  -----------------------*/
template <typename U>
std::enable_if_t<std::is_same_v<U, bool>, chips<bool>>
operator&&(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator&&", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::logical_and<bool>());
    }
    return res;
}

template <typename U>
std::enable_if_t<std::is_same_v<U, bool>, chips<bool>>
operator||(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator||", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::logical_or<bool>());
    }
    return res;
}

template <typename U>
std::enable_if_t<std::is_same_v<U, bool>, chips<bool>>
operator^(const chips<U> &lhs, const chips<U> &rhs) // exclusive‑or
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator^", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::bit_xor<bool>());
    }
    return res;
}

/*-----------------------  comparisons (int / double)  -----------------------*/
template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double> || std::is_same_v<U, bool>), chips<bool>>
operator==(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator==", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::equal_to<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double> || std::is_same_v<U, bool>), chips<bool>>
operator!=(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator!=", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::not_equal_to<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<bool>>
operator<(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator<", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::less<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<bool>>
operator<=(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator<=", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::less_equal<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<bool>>
operator>(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator>", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::greater<U>());
    }
    return res;
}

template <typename U>
std::enable_if_t<(std::is_same_v<U, int> || std::is_same_v<U, double>), chips<bool>>
operator>=(const chips<U> &lhs, const chips<U> &rhs)
{
    const chips<U> l = chips_conform(lhs, rhs);
    const chips<U> r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("operator>=", l.shape(), r.shape());
    chips<bool> res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       std::greater_equal<U>());
    }
    return res;
}

/*-----------------------  convenient type aliases  -----------------------*/

template <typename T>
const chips<T>& chips_iterable(const chips<T>& c) { return c; }

template <typename P>
auto chips_iterable(const P& p) -> decltype(p.materialize()) { return p.materialize(); }

using chips_int = chips<int>;
using chips_bool = chips<bool>;
using chips_float = chips<double>; // float name used to match the BIP compiler namings

template <typename T>
chips<T> chips_absent()
{
    chips<T> c(std::vector<int>{1}, std::vector<T>{T{}});
    c.absent_ = true;
    return c;
}

inline chips_int create_absent_chips_int() { return chips_absent<int>(); }
inline chips_float create_absent_chips_float() { return chips_absent<double>(); }
inline chips_bool create_absent_chips_bool() { return chips_absent<bool>(); }




/*=====================================================================
 *  chips_any : type-erased holder for one of chips_int/chips_bool/chips_float
 *  Used by the code generator when a static type cannot be resolved
 *  (e.g. forward-referenced loop variables, unresolved function returns).
 *=====================================================================*/
class chips_any
{
public:
    using storage_type = std::variant<chips_int, chips_bool, chips_float>;

    chips_any() = default;
    chips_any(chips_int v) : value_(std::move(v)) {}
    chips_any(chips_bool v) : value_(std::move(v)) {}
    chips_any(chips_float v) : value_(std::move(v)) {}

    const storage_type &value() const noexcept { return value_; }
    storage_type &value() noexcept { return value_; }

    // enables static_cast<chips_int>(someChipsAny), etc.
    template <typename U>
    explicit operator U() const
    {
        if (const U *p = std::get_if<U>(&value_))
            return *p;
        throw std::bad_variant_access();
    }

private:
    storage_type value_;
};

namespace chips_any_detail
{
    template <typename BinOp>
    chips_any visit_binary(const chips_any &lhs, const chips_any &rhs, BinOp &&op, const char *opName)
    {
        return std::visit([&](const auto &a, const auto &b) -> chips_any
        {
            using L = std::decay_t<decltype(a)>;
            using R = std::decay_t<decltype(b)>;
            if constexpr (std::is_same_v<L, R> &&
                          !std::is_same_v<std::invoke_result_t<BinOp &, const L &, const R &>, chips_any>)
                return op(a, b);
            else
                throw std::invalid_argument(std::string("chips_any ") + opName + " : unsupported underlying types");
        }, lhs.value(), rhs.value());
    }

    template <typename UnOp>
    chips_any visit_unary(const chips_any &v, UnOp &&op, const char *opName)
    {
        return std::visit([&](const auto &a) -> chips_any
        {
            using A = std::decay_t<decltype(a)>;
            if constexpr (!std::is_same_v<std::invoke_result_t<UnOp &, const A &>, chips_any>)
                return op(a);
            else
                throw std::invalid_argument(std::string("chips_any ") + opName + " : unsupported underlying type");
        }, v.value());
    }
}

inline chips_any operator+(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a + b; }, "operator+"); }

inline chips_any operator-(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a - b; }, "operator-"); }

inline chips_any operator*(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a * b; }, "operator*"); }

inline chips_any operator/(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a / b; }, "operator/"); }

inline chips_any operator%(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a % b; }, "operator%"); }

inline chips_any operator&&(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a && b; }, "operator&&"); }

inline chips_any operator||(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a || b; }, "operator||"); }

inline chips_any operator==(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a == b; }, "operator=="); }

inline chips_any operator!=(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a != b; }, "operator!="); }

inline chips_any operator<(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a < b; }, "operator<"); }

inline chips_any operator<=(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a <= b; }, "operator<="); }

inline chips_any operator>(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a > b; }, "operator>"); }

inline chips_any operator>=(const chips_any &lhs, const chips_any &rhs)
{ return chips_any_detail::visit_binary(lhs, rhs, [](const auto &a, const auto &b) { return a >= b; }, "operator>="); }

inline chips_any operator-(const chips_any &v)
{ return chips_any_detail::visit_unary(v, [](const auto &a) { return -a; }, "unary operator-"); }

inline chips_any operator!(const chips_any &v)
{ return chips_any_detail::visit_unary(v, [](const auto &a) { return !a; }, "unary operator!"); }


template <typename T>
chips<T>::chips(const chips_any &rhs)
    : chips(std::get<chips<T>>(rhs.value()))
{
}

template <typename T>
chips<T> &chips<T>::operator=(const chips_any &rhs)
{
    *this = std::get<chips<T>>(rhs.value());
    return *this;
}

template <typename T>
typename chips<T>::slice_proxy &chips<T>::slice_proxy::operator=(const chips_any &value)
{
    return *this = std::get<chips<T>>(value.value());
}

/*=====================================================================
 *  isqrt,fsqrt,imin,imax,fmin and fmax,sin,soc,tan,asin,acos,atan,exp,log
 *=====================================================================*/

inline chips_int imin(const chips_int &lhs, const chips_int &rhs)
{
    const chips_int l = chips_conform(lhs, rhs);
    const chips_int r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("imin", l.shape(), r.shape());
    chips_int res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       [](int a, int b) { return std::min(a, b); });
    }
    return res;
}

inline chips_int imax(const chips_int &lhs, const chips_int &rhs)
{
    const chips_int l = chips_conform(lhs, rhs);
    const chips_int r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("imax", l.shape(), r.shape());
    chips_int res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       [](int a, int b) { return std::max(a, b); });
    }
    return res;
}

inline chips_float fmin(const chips_float &lhs, const chips_float &rhs)
{
    const chips_float l = chips_conform(lhs, rhs);
    const chips_float r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("fmin", l.shape(), r.shape());
    chips_float res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       [](double a, double b) { return std::min(a, b); });
    }
    return res;
}

inline chips_float fmax(const chips_float &lhs, const chips_float &rhs)
{
    const chips_float l = chips_conform(lhs, rhs);
    const chips_float r = chips_conform(rhs, lhs);
    if (l.shape() != r.shape())
        chips_diag::shape_mismatch("fmax", l.shape(), r.shape());
    chips_float res(l.shape());
    res.stopFlag = l.stopFlag || r.stopFlag;
    res.absent_ = l.absent() && r.absent();
    if (!res.stopFlag)
    {
        std::transform(l.data().begin(), l.data().end(),
                       r.data().begin(),
                       res.data().begin(),
                       [](double a, double b) { return std::max(a, b); });
    }
    return res;
}


inline chips_int isqrt(const chips_int &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("isqrt only accepts singletons");
    chips_int res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = (int) std::sqrt(operand.data().at(0));
    }
    return res;
}

inline chips_float fsqrt(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("fsqrt only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = std::sqrt(operand.data().at(0));
    }
    return res;
}

inline chips_float sin(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("sin only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = sin(operand.data().at(0));
    }
    return res;
}

inline chips_float cos(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("cos only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = cos(operand.data().at(0));
    }
    return res;
}

inline chips_float tan(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("tan only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = tan(operand.data().at(0));
    }
    return res;
}

inline chips_float asin(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("asin only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = asin(operand.data().at(0));
    }
    return res;
}

inline chips_float acos(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("acos only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = acos(operand.data().at(0));
    }
    return res;
}

inline chips_float atan(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("atan only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = atan(operand.data().at(0));
    }
    return res;
}

inline chips_float exp(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("exp only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = exp(operand.data().at(0));
    }
    return res;
}

inline chips_float log(const chips_float &operand)
{
    if (operand.shape() != std::vector<int>{1})
        chips_diag::error("log only accepts singletons");
    chips_float res(operand.shape());
    res.stopFlag = operand.stopFlag;
    if (!res.stopFlag)
    {
        res = log(operand.data().at(0));
    }
    return res;
}




/*=====================================================================
 *  ones : fill with 1
 *=====================================================================*/
inline chips<int> ones(const chips<int> &first) // base‑case for one dimension
{
    // Verify that the argument really is a scalar chip (shape == {1})
    if (first.shape().size() != 1 || first.shape()[0] != 1)
        throw std::invalid_argument("ones(): each dimension argument must be a chips<int> of shape (1)");

    // Extract the single integer value that defines the size of this dimension
    int dim = first.data()[0]; // same as first({0}) but avoids extra vector creation

    // Build the shape vector (just one element)
    std::vector<int> shape{dim};

    if (first.stopFlag)
    {
        chips<int> res(std::move(shape));
        res.stopFlag = true;
        return res;
    }

    // Number of elements = product(shape) = dim
    std::vector<int> data(static_cast<std::size_t>(dim), 1); // fill with 1s

    return chips<int>(std::move(shape), std::move(data));
}

template <typename... Rest>
chips<int> ones(const chips<int> &first, const Rest &...rest)
{
    std::vector<int> shape;
    bool anyStop = false;

    auto push_dim = [&](const chips<int> &c)
    {
        if (c.shape().size() != 1 || c.shape()[0] != 1)
            throw std::invalid_argument(
                "ones(): each dimension argument must be a chips<int> of shape (1)");
        shape.push_back(c.data()[0]); // scalar value stored in the chip
        anyStop = anyStop || c.stopFlag;
    };

    push_dim(first);
    (push_dim(rest), ...);

    if (anyStop)
    {
        chips<int> res(std::move(shape));
        res.stopFlag = true;
        return res;
    }

    std::size_t total = 1;
    for (int d : shape)
        total *= static_cast<std::size_t>(d);

    std::vector<int> data(total, 1);

    return chips<int>(std::move(shape), std::move(data));
}

/*=====================================================================
 *  range : 0 … (product‑of‑dims – 1)
 *=====================================================================*/
inline chips<int> range(const chips<int> &first) // 1‑dim overload
{
    if (first.shape().size() != 1 || first.shape()[0] != 1)
        throw std::invalid_argument(
            "range(): each dimension argument must be a chips<int> of shape (1)");

    int dim = first.data()[0];
    std::vector<int> shape{dim};

    if (first.stopFlag)
    {
        chips<int> res(std::move(shape));
        res.stopFlag = true;
        return res;
    }

    std::vector<int> data;
    data.reserve(static_cast<std::size_t>(dim));
    for (int i = 0; i < dim; ++i)
        data.push_back(i); // 0,1,…,dim‑1

    return chips<int>(std::move(shape), std::move(data));
}

template <typename... Rest>
chips<int> range(const chips<int> &first, const Rest &...rest) // variadic overload
{
    std::vector<int> shape;
    bool anyStop = false;
    auto push_dim = [&](const chips<int> &c)
    {
        if (c.shape().size() != 1 || c.shape()[0] != 1)
            throw std::invalid_argument(
                "range(): each dimension argument must be a chips<int> of shape (1)");
        shape.push_back(c.data()[0]);
        anyStop = anyStop || c.stopFlag;
    };
    push_dim(first);
    (push_dim(rest), ...);

    if (anyStop)
    {
        chips<int> res(std::move(shape));
        res.stopFlag = true;
        return res;
    }

    std::size_t total = 1;
    for (int d : shape)
        total *= static_cast<std::size_t>(d);

    std::vector<int> data;
    data.reserve(total);
    for (std::size_t i = 0; i < total; ++i)
        data.push_back(static_cast<int>(i));

    return chips<int>(std::move(shape), std::move(data));
}

/*=====================================================================
 *  zeros : fill with 0
 *=====================================================================*/
inline chips<int> zeros(const chips<int> &first) // 1‑dim overload
{
    if (first.shape().size() != 1 || first.shape()[0] != 1)
        throw std::invalid_argument(
            "zeros(): each dimension argument must be a chips<int> of shape (1)");

    int dim = first.data()[0];
    std::vector<int> shape{dim};

    if (first.stopFlag)
    {
        chips<int> res(std::move(shape));
        res.stopFlag = true;
        return res;
    }

    std::vector<int> data(static_cast<std::size_t>(dim), 0); // all zeros
    return chips<int>(std::move(shape), std::move(data));
}

template <typename... Rest>
chips<int> zeros(const chips<int> &first, const Rest &...rest) // variadic overload
{
    std::vector<int> shape;
    bool anyStop = false;
    auto push_dim = [&](const chips<int> &c)
    {
        if (c.shape().size() != 1 || c.shape()[0] != 1)
            throw std::invalid_argument(
                "zeros(): each dimension argument must be a chips<int> of shape (1)");
        shape.push_back(c.data()[0]);
        anyStop = anyStop || c.stopFlag;
    };
    push_dim(first);
    (push_dim(rest), ...);

    if (anyStop)
    {
        chips<int> res(std::move(shape));
        res.stopFlag = true;
        return res;
    }

    std::size_t total = 1;
    for (int d : shape)
        total *= static_cast<std::size_t>(d);

    std::vector<int> data(total, 0); // all zeros
    return chips<int>(std::move(shape), std::move(data));
}

/*=====================================================================
 *  randin01 : returns a chips<double> containing a single random number
 *  uniformly distributed in [0,1)
 *=====================================================================*/
inline chips_float randin01()
{
    // Thread‑local generator – each thread gets its own engine.
    thread_local static std::mt19937 engine{
        []
        {
            std::random_device rd;
            return rd();
        }()};

    // Uniform distribution on [0,1)
    // we need to use the next value after 1.0 to avoid rounding errors
    // (uniform_real_distribution is based on computation over integers and not doubles)
    static thread_local std::uniform_real_distribution<double> dist(0.0, std::nextafter(1.0, 2.0));

    double value = dist(engine);

    std::vector<int> shape{1};
    std::vector<double> data{value};

    return chips_float(std::move(shape), std::move(data));
}

/*=====================================================================
 *  is_fresh : returns a chips<bool> containing a single true if the
 *  variable has been updated since the last component clk cycle
 *=====================================================================*/
template <typename U>
chips<bool> is_fresh(chips<U> var)
{
    return var.is_fresh();
}


template <typename T>
inline void chips_receive(chips<T> &current, const chips<T> &incoming)
{
    if (incoming.stopFlag)
        current.tick();
    else
        current = incoming;
}

/*=====================================================================
 *  chips_reset : assignment that adopts the shape of the right-hand side
 *  (used for function outputs, whose shape is the shape of their expression)
 *=====================================================================*/
template <typename T>
inline void chips_reset(chips<T> &lhs, const chips<T> &rhs)
{
    lhs.reset_to(rhs);
}

template <typename T>
inline void chips_reset(chips<T> &lhs, const chips_any &rhs)
{
    lhs.reset_to(std::get<chips<T>>(rhs.value()));
}

inline void chips_reset(chips_any &lhs, const chips_any &rhs)
{
    lhs = rhs;
}

/*=====================================================================
 *  create_chips_* : initial values of BIP data, built from a native value
 *  and, for arrays, the dimensions of the declared variable
 *=====================================================================*/
template <typename T, typename... Dims>
inline chips<T> create_filled_chips(T value, Dims... dims)
{
    static_assert(std::conjunction_v<std::is_integral<Dims>...>, "dimensions must be integers");
    if constexpr (sizeof...(Dims) == 0)
    {
        return chips<T>(std::vector<int>{1}, std::vector<T>{value});
    }
    else
    {
        chips<T> res(std::vector<int>{static_cast<int>(dims)...});
        std::fill(res.data().begin(), res.data().end(), value);
        return res;
    }
}

template <typename... Dims>
inline chips_int create_chips_int(int value, Dims... dims)
{
    return create_filled_chips<int>(value, dims...);
}

template <typename... Dims>
inline chips_float create_chips_float(double value, Dims... dims)
{
    return create_filled_chips<double>(value, dims...);
}

template <typename... Dims>
inline chips_bool create_chips_bool(bool value, Dims... dims)
{
    return create_filled_chips<bool>(value, dims...);
}

/*=====================================================================
 *  chips_make_shaped / chips_fill_from : initial values of contextual data
 *=====================================================================*/
template <typename T>
inline chips<T> chips_make_shaped(T value, std::initializer_list<chips_int> dims)
{
    std::vector<int> shape;
    for (const chips_int &d : dims)
        shape.push_back(d.data().at(0));
    if (shape.empty())
        shape.push_back(1);
    chips<T> res(shape);
    std::fill(res.data().begin(), res.data().end(), value);
    return res;
}

template <typename T, typename U>
inline void chips_fill_from(chips<T> &target, const chips<U> &init)
{
    if (init.data().size() == 1)
        std::fill(target.data().begin(), target.data().end(), static_cast<T>(init.data()[0]));
    else if (init.data().size() == target.data().size())
        std::transform(init.data().begin(), init.data().end(), target.data().begin(),
                       [](const U &v) { return static_cast<T>(v); });
    else
        chips_diag::shape_mismatch("chips_fill_from", target.shape(), init.shape());
}

namespace chips_print_detail
{
    template <typename T>
    void print_value(std::ostream &os, const T &v)
    {
        if constexpr (std::is_same_v<T, bool>)
            os << (v ? "true" : "false");
        else
            os << v;
    }

    template <typename T>
    void print_block(std::ostream &os, const chips<T> &c, std::size_t dim, std::size_t &pos)
    {
        const std::size_t extent = static_cast<std::size_t>(c.shape()[dim]);
        os << '[';
        for (std::size_t i = 0; i < extent; ++i)
        {
            if (i)
                os << ", ";
            if (dim + 1 == c.shape().size())
                print_value<T>(os, c.data()[pos++]);
            else
                print_block(os, c, dim + 1, pos);
        }
        os << ']';
    }
}

template <typename T>
std::ostream &operator<<(std::ostream &os, const chips<T> &c)
{
    if (c.stopFlag)
        return os << "stop";
    if (c.shape().empty() || c.data().empty())
        return os << "[]";
    if (c.shape().size() == 1 && c.shape()[0] == 1)
    {
        chips_print_detail::print_value<T>(os, c.data()[0]);
        return os;
    }
    std::size_t pos = 0;
    chips_print_detail::print_block(os, c, 0, pos);
    return os;
}

inline std::ostream &operator<<(std::ostream &os, const chips_any &c)
{
    std::visit([&os](const auto &v) { os << v; }, c.value());
    return os;
}

inline std::string chips_trim(const std::string &text)
{
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos)
        return "";
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

inline std::vector<std::string> chips_csv_fields(const std::string &line)
{
    std::vector<std::string> fields;
    std::string current;
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        const char c = line[i];
        if (quoted)
        {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"')
            {
                current += '"';
                ++i;
            }
            else if (c == '"')
                quoted = false;
            else
                current += c;
        }
        else if (c == '"')
            quoted = true;
        else if (c == ',')
        {
            fields.push_back(chips_trim(current));
            current.clear();
        }
        else
            current += c;
    }
    if (quoted)
        throw std::runtime_error("chips_fromfile: unterminated quoted field in '" + line + "'");
    fields.push_back(chips_trim(current));
    return fields;
}


template <typename T>
T chips_parse_literal(const std::string &text, const char *location, const char *path)
{
    static const std::regex bool_re("true|false");
    static const std::regex int_re("-?[0-9]+");
    static const std::regex float_re("-?(\\.[0-9]+|[0-9]+\\.[0-9]*)");
    // static const std::regex float_re("-?(\\.[0-9]+|[0-9]+\\.[0-9]*)([eE][+-]?[0-9]+)?");
    const auto fail = [&](const std::string &expected)
    {
        return std::runtime_error(std::string("chips_fromfile: ") + location + ": value '" + text +
                                  "' read from '" + path + "' is not a valid " + expected + " literal");
    };
    try
    {
        if constexpr (std::is_same_v<T, bool>)
        {
            if (!std::regex_match(text, bool_re))
                throw fail("bool");
            return text == "true";
        }
        else if constexpr (std::is_integral_v<T>)
        {
            if (!std::regex_match(text, int_re))
                throw fail("int");
            return static_cast<T>(std::stoi(text));
        }
        else if constexpr (std::is_floating_point_v<T>)
        {
            if (!std::regex_match(text, float_re))
                throw fail("float");
            return static_cast<T>(std::stod(text));
        }
        else
            static_assert(sizeof(T) == 0, "chips_fromfile: unsupported type");
    }
    catch (const std::out_of_range &)
    {
        throw fail("in-range");
    }
}

inline std::vector<std::string> chips_array_elements(const std::string &value, const char *location, const char *path)
{
    const auto fail = [&](const std::string &reason)
    {
        return std::runtime_error(std::string("chips_fromfile: ") + location + ": " + reason + " in '" + path + "'");
    };
    if (value.size() < 2 || value.back() != ']')
        throw fail("malformed array '" + value + "'");
    std::vector<std::string> elements;
    std::string current;
    int nesting = 0;
    for (std::size_t i = 1; i + 1 < value.size(); ++i)
    {
        const char c = value[i];
        if (c == '[')
            ++nesting;
        else if (c == ']' && --nesting < 0)
            throw fail("unbalanced brackets in '" + value + "'");
        if (c == ',' && nesting == 0)
        {
            elements.push_back(current);
            current.clear();
        }
        else
            current += c;
    }
    if (nesting != 0)
        throw fail("unbalanced brackets in '" + value + "'");
    if (!chips_trim(current).empty() || !elements.empty())
        elements.push_back(current);
    return elements;
}

template <typename T>
std::vector<int> chips_fromfile_flatten(const std::vector<std::string> &elements, std::vector<T> &data,
                                        const char *location, const char *path)
{
    std::vector<int> sub;
    for (std::size_t i = 0; i < elements.size(); ++i)
    {
        const std::string value = chips_trim(elements[i]);
        std::vector<int> shape;
        if (!value.empty() && value.front() == '[')
            shape = chips_fromfile_flatten<T>(chips_array_elements(value, location, path), data, location, path);
        else
            data.push_back(chips_parse_literal<T>(value, location, path));
        if (i == 0)
            sub = shape;
        else if (shape != sub)
            throw std::runtime_error(std::string("chips_fromfile: ") + location + ": values of inconsistent shapes " +
                                     chips_diag::format_shape(sub) + " and " + chips_diag::format_shape(shape) +
                                     " in '" + path + "'");
    }
    sub.insert(sub.begin(), static_cast<int>(elements.size()));
    return sub;
}

template <typename T>
chips<T> chips_fromfile_value(const std::vector<std::string> &fields, const char *location, const char *path)
{
    std::vector<T> data;
    std::vector<int> shape = chips_fromfile_flatten<T>(fields, data, location, path);
    return chips<T>(std::move(shape), std::move(data));
}

inline void chips_fromfile_open(std::ifstream &in, const char *location, const char *path)
{
    if (in.is_open())
        return;
    in.open(path);
    if (!in)
        throw std::runtime_error(std::string("chips_fromfile: ") + location + ": cannot open '" + path + "'");
}
struct chips_fromfile_state
{
    std::ifstream in;
    bool has_current = false;
    std::vector<std::string> current;
};

inline chips_fromfile_state &chips_fromfile_stream(const std::string &instance, const char *key)
{
    static std::mutex m;
    static std::map<std::string, chips_fromfile_state> states;
    const std::lock_guard<std::mutex> lock(m);
    return states[instance + '\x1f' + key];
}

inline std::vector<std::string> chips_fromfile_next_line(chips_fromfile_state &state, const char *location, const char *path,
                                                         const char *mode, int ticks)
{
    const auto fail = [&](const std::string &reason)
    {
        return std::runtime_error(std::string("chips_fromfile: ") + location + ": " + reason + " in '" + path + "'");
    };
    const std::string m(mode);
    std::ifstream &in = state.in;
    chips_fromfile_open(in, location, path);
    std::string line;

    if (m == "ONCE")
    {
        if (!std::getline(in, line))
            throw fail("no more lines to read");
        return chips_csv_fields(line);
    }

    if (m == "LOOP")
    {
        if (!std::getline(in, line))
        {
            in.clear();
            in.seekg(0);
            if (!std::getline(in, line))
                throw fail("no line to read");
        }
        return chips_csv_fields(line);
    }

    const std::streampos start = in.tellg();
    if (!std::getline(in, line))
    {
        in.clear();
        if (!state.has_current)
            throw fail("no line to read");
        return state.current;
    }
    std::vector<std::string> fields = chips_csv_fields(line);
    if (fields.size() < 2)
        throw fail("line '" + line + "' has no value after its tick column");
    const int tick = chips_parse_literal<int>(fields[0], location, path);
    if (tick < ticks)
        throw fail("tick " + std::to_string(tick) + " was missed (current tick is " + std::to_string(ticks) + ")");
    if (tick > ticks)
    {
        in.seekg(start);
        if (!state.has_current)
            throw fail("no value before tick " + std::to_string(tick) + " (current tick is " + std::to_string(ticks) + ")");
        return state.current;
    }
    fields.erase(fields.begin());
    state.current = std::move(fields);
    state.has_current = true;
    return state.current;
}

extern const char *const chips_probe_dir;

inline std::string chips_csv_field(const std::string &text)
{
    if (text.find_first_of(",\"\r\n") == std::string::npos)
        return text;
    std::string out = "\"";
    for (char c : text)
    {
        if (c == '"')
            out += '"';
        out += c;
    }
    return out + "\"";
}

inline std::string chips_probe_safe_name(const std::string &text)
{
    std::string out;
    for (char c : text)
        out += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '.' ? c : '_';
    return out.empty() ? "_" : out;
}

template <typename T>
std::string chips_probe_literal(const T &v)
{
    if constexpr (std::is_same_v<T, bool>)
        return v ? "true" : "false";
    else if constexpr (std::is_floating_point_v<T>)
    {
        char buffer[512];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), v, std::chars_format::fixed);
        std::string text(buffer, result.ptr);
        return text.find_first_of(".ni") != std::string::npos ? text : text + ".0";
        // const auto result = std::to_chars(buffer, buffer + sizeof(buffer), v);
        // std::string text(buffer, result.ptr);
        // if (text.find_first_of(".ni") != std::string::npos)
        //     return text;
        // const std::size_t exponent = text.find('e');
        // return exponent == std::string::npos ? text + ".0" : text.insert(exponent, ".0");
    }
    else
    {
        std::ostringstream text;
        text << v;
        return text.str();
    }
}

template <typename T>
std::string chips_probe_block(const chips<T> &c, std::size_t dim, std::size_t &pos)
{
    if (dim == c.shape().size())
        return chips_probe_literal<T>(c.data()[pos++]);
    std::string out = "[";
    for (int i = 0; i < c.shape()[dim]; ++i)
        out += (i ? "," : "") + chips_probe_block(c, dim + 1, pos);
    return out + "]";
}

template <typename T>
std::vector<std::string> chips_probe_fields(const chips<T> &c)
{
    if (c.shape().empty() || c.data().empty())
        return {"[]"};
    if (c.shape().size() == 1 && c.shape()[0] == 1)
        return {chips_probe_literal<T>(c.data()[0])};
    std::vector<std::string> fields;
    std::size_t pos = 0;
    for (int i = 0; i < c.shape()[0]; ++i)
        fields.push_back(chips_probe_block(c, 1, pos));
    return fields;
}

inline std::vector<std::string> chips_probe_fields(const chips_any &c)
{
    return std::visit([](const auto &v) { return chips_probe_fields(v); }, c.value());
}

template <typename T>
std::vector<std::string> chips_probe_fields(const T &v)
{
    return {chips_probe_literal<T>(v)};
}

class chips_probe_files
{
public:
    static chips_probe_files &get()
    {
        static chips_probe_files files;
        return files;
    }

    void write(const std::string &base_instance, int ticks, int resets, const char *stem, const char *location,
               const char *expression, const std::vector<std::string> &fields)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        const std::string instance = resets > 0 ? base_instance + "_reset" + std::to_string(resets) : base_instance;
        const std::string name = std::string(stem) + "_" + chips_probe_safe_name(instance) + ".csv";
        auto it = streams_.find(name);
        if (it == streams_.end())
        {
            if (streams_.size() >= max_open_)
                streams_.clear();
            const bool created = created_.insert(name).second;
            if (created)
                index_ << chips_csv_field(name) << ',' << chips_csv_field(instance) << ','
                       << chips_csv_field(location) << ',' << chips_csv_field(expression) << '\n' << std::flush;
            it = streams_.emplace(name, std::ofstream(dir_ / name, created ? std::ios::trunc : std::ios::app)).first;
            if (!it->second)
                throw std::runtime_error("chips_probe: cannot open '" + (dir_ / name).string() + "'");
        }
        std::ofstream &out = it->second;
        out << ticks;
        for (const std::string &field : fields)
            out << ',' << chips_csv_field(field);
        out << '\n' << std::flush;
    }

private:
    static constexpr std::size_t max_open_ = 256;
    std::mutex mutex_;
    std::filesystem::path dir_;
    std::ofstream index_;
    std::map<std::string, std::ofstream> streams_;
    std::set<std::string> created_;

    chips_probe_files() : dir_(chips_probe_dir)
    {
        const std::filesystem::path index = dir_ / "index.csv";
        std::ifstream previous(index);
        std::string line;
        if (previous && std::getline(previous, line))
            while (std::getline(previous, line))
            {
                const std::string name = chips_csv_fields(line).at(0);
                if (!name.empty() && name.find('/') == std::string::npos)
                    std::filesystem::remove(dir_ / name);
            }
        previous.close();
        std::filesystem::create_directories(dir_);
        index_.open(index, std::ios::trunc);
        if (!index_)
            throw std::runtime_error("chips_probe: cannot open '" + index.string() + "'");
        index_ << "file,instance,location,expression\n" << std::flush;
    }
};

template <typename T>
void chips_probe(const std::string &instance, int ticks, int resets, const char *stem, const char *location,
                 const char *expression, const T &value)
{
    chips_probe_files::get().write(instance, ticks, resets, stem, location, expression, chips_probe_fields(value));
}

#endif // CHIPS_HPP
