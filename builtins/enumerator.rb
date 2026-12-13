# Enumerator block methods walked one element at a time.
#
# The C emitters for map, select, each_slice and the rest take an Enumerator
# receiver through to_a first, which never returns for an endless one
# (Enumerator.new { |y| loop { y << ... } }, [1, 2].cycle): a block that
# means to `break` out of it never ran. When such a call's block does break,
# the analyzer rewrites `enum.m(args) { ... }` into `__enumw_m(enum, args)
# { ... }` (desugar_enum_walk_calls). These are ordinary top-level methods:
# their `recv.each` walks the Enumerator lazily, and a `break` in the
# caller's block leaves the helper with the break value, as it leaves the
# method in Ruby. Spliced only into a program that can make an Enumerator.

def __enumw_map(recv)
  acc = []
  recv.each { |x| acc << yield(x) }
  acc
end

def __enumw_select(recv)
  acc = []
  recv.each { |x| acc << x if yield(x) }
  acc
end

def __enumw_reject(recv)
  acc = []
  recv.each { |x| acc << x unless yield(x) }
  acc
end

def __enumw_filter_map(recv)
  acc = []
  recv.each do |x|
    v = yield(x)
    acc << v if v
  end
  acc
end

def __enumw_each_with_object(recv, memo)
  recv.each { |x| yield x, memo }
  memo
end

def __enumw_inject0(recv)
  first = true
  acc = nil
  recv.each do |x|
    if first
      acc = x
      first = false
    else
      acc = yield(acc, x)
    end
  end
  acc
end

def __enumw_inject1(recv, init)
  acc = init
  recv.each { |x| acc = yield(acc, x) }
  acc
end

def __enumw_with_index(recv, off = 0)
  i = off
  recv.each do |x|
    yield x, i
    i += 1
  end
  recv
end

# str.each_char.with_index { } (and each_line / each_byte / each_codepoint)
# with a block that breaks: the String's pieces walked with a counter, the
# String itself the answer when no break is taken (desugar's rewrite of the
# walk onto the piece array keeps the element types exact)
def __enumw_str_chars_with_index(str, off = 0)
  i = off
  str.chars.each do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_str_lines_with_index(str, off = 0)
  i = off
  str.lines.each do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_str_bytes_with_index(str, off = 0)
  i = off
  str.bytes.each do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_str_codepoints_with_index(str, off = 0)
  i = off
  str.codepoints.each do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_each_slice(recv, n)
  buf = []
  recv.each do |x|
    buf << x
    if buf.size == n
      yield buf
      buf = []
    end
  end
  yield buf unless buf.empty?
  recv
end

def __enumw_each_cons(recv, n)
  buf = []
  recv.each do |x|
    buf << x
    buf.shift if buf.size > n
    yield buf.dup if buf.size == n
  end
  recv
end

def __enumw_each_entry(recv)
  recv.each { |x| yield x }
  recv
end

# str.each_char.m { } for a method m that can answer before the end (all?,
# any?, none?, one?, find, find_index, take_while, include?, first): the
# characters walked in place by each_char's block form, the walk left at the
# answer, where the Enumerator's to_a made every character first
# (desugar_str_stop_calls). The _wi forms are each_char.with_index(off) and
# each_char.each_with_index, the block given the character and its index.

def __strw_chars_all(str)
  str.each_char { |c| return false unless yield(c) }
  true
end

def __strw_chars_all_p(str, pat)
  str.each_char { |c| return false unless pat === c }
  true
end

def __strw_chars_any(str)
  str.each_char { |c| return true if yield(c) }
  false
end

def __strw_chars_any_p(str, pat)
  str.each_char { |c| return true if pat === c }
  false
end

def __strw_chars_none(str)
  str.each_char { |c| return false if yield(c) }
  true
end

def __strw_chars_none_p(str, pat)
  str.each_char { |c| return false if pat === c }
  true
end

def __strw_chars_one(str)
  seen = false
  str.each_char do |c|
    if yield(c)
      return false if seen
      seen = true
    end
  end
  seen
end

def __strw_chars_one_p(str, pat)
  seen = false
  str.each_char do |c|
    if pat === c
      return false if seen
      seen = true
    end
  end
  seen
end

def __strw_chars_find(str)
  str.each_char { |c| return c if yield(c) }
  nil
end

def __strw_chars_find_index(str)
  i = 0
  str.each_char do |c|
    return i if yield(c)
    i += 1
  end
  nil
end

def __strw_chars_find_index_of(str, obj)
  i = 0
  str.each_char do |c|
    return i if c == obj
    i += 1
  end
  nil
end

def __strw_chars_include(str, obj)
  str.each_char { |c| return true if c == obj }
  false
end

def __strw_chars_first(str)
  str.each_char { |c| return c }
  nil
end

def __strw_chars_first_n(str, n)
  raise ArgumentError, "attempt to take negative size" if n < 0
  acc = []
  return acc if n == 0
  str.each_char do |c|
    acc << c
    return acc if acc.size == n
  end
  acc
end

def __strw_chars_take_while(str)
  acc = []
  str.each_char do |c|
    return acc unless yield(c)
    acc << c
  end
  acc
end

def __strw_chars_wi_all(str, off = 0)
  i = off
  str.each_char do |c|
    return false unless yield(c, i)
    i += 1
  end
  true
end

def __strw_chars_wi_any(str, off = 0)
  i = off
  str.each_char do |c|
    return true if yield(c, i)
    i += 1
  end
  false
end

def __strw_chars_wi_none(str, off = 0)
  i = off
  str.each_char do |c|
    return false if yield(c, i)
    i += 1
  end
  true
end

def __strw_chars_wi_one(str, off = 0)
  i = off
  seen = false
  str.each_char do |c|
    if yield(c, i)
      return false if seen
      seen = true
    end
    i += 1
  end
  seen
end

def __strw_chars_wi_find(str, off = 0)
  i = off
  str.each_char do |c|
    return [c, i] if yield(c, i)
    i += 1
  end
  nil
end

def __strw_chars_wi_find_index(str, off = 0)
  i = off
  k = 0
  str.each_char do |c|
    return k if yield(c, i)
    i += 1
    k += 1
  end
  nil
end

def __strw_chars_wi_take_while(str, off = 0)
  i = off
  acc = []
  str.each_char do |c|
    return acc unless yield(c, i)
    acc << [c, i]
    i += 1
  end
  acc
end
