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

# (map's block and filter_map's take the values of a step as each yields
# them, where the others take one value, a step of several packed)
def __enumw_map(recv)
  acc = []
  recv.each { |*x| acc << yield(*x); nil }
  acc
end

def __enumw_select(recv)
  acc = []
  recv.each { |x| acc << x if yield(x); nil }
  acc
end

def __enumw_reject(recv)
  acc = []
  recv.each { |x| acc << x unless yield(x); nil }
  acc
end

def __enumw_filter_map(recv)
  acc = []
  recv.each do |*x|
    v = yield(*x)
    acc << v if v
    nil
  end
  acc
end

# (Floats are added with the compensation sum's emitter adds them with)
def __enumw_sum0(recv)
  acc = __enum_sum_start(0)
  recv.each do |*values|
    x = values.size > 1 ? values : values[0]
    __enum_sum_step(acc, yield(x))
    nil
  end
  __enum_sum_result(acc)
end

def __enumw_sum1(recv, init)
  acc = __enum_sum_start(init)
  recv.each do |*values|
    x = values.size > 1 ? values : values[0]
    __enum_sum_step(acc, yield(x))
    nil
  end
  __enum_sum_result(acc)
end

# (sum(*a), whose count only the run tells)
def __enumw_sum_splat(recv, init = 0, *more)
  raise ArgumentError, "wrong number of arguments (given #{more.size + 1}, expected 0..1)" unless more.empty?
  __enumw_sum1(recv, init) { |x| yield x }
end

# (uniq's and sort_by's block take each value as it is made, ahead of the next;
# uniq's takes the values of a step as map's does, and the step is kept whole)
def __enumw_uniq(recv)
  seen = {}
  acc = []
  recv.each do |*x|
    k = yield(*x)
    unless seen.key?(k)
      seen[k] = true
      acc << (x.size > 1 ? x : x[0])
    end
    nil
  end
  acc
end

def __enumw_sort_by(recv)
  pairs = []
  recv.each do |*values|
    x = values.size > 1 ? values : values[0]
    pairs << [yield(x), x]
    nil
  end
  pairs.sort_by { |pr| pr[0] }.map { |pr| pr[1] }
end

# (zip's block takes each tuple as the receiver makes its value; the other side is read by index)
def __enumw_zip1(recv, other)
  i = 0
  recv.each do |*values|
    x = values.size > 1 ? values : values[0]
    yield([x, other[i]])
    i += 1
    nil
  end
  nil
end

# (does zip(*a) { } take __enumw_zips's walk?)
def __enumw_zips_takes(others)
  i = 0
  while i < others.size
    return false unless Array === others[i]
    i += 1
  end
  i > 1
end

# (zip(a, b) { }, whose Arrays come as one)
def __enumw_zips(recv, others)
  i = 0
  recv.each do |*values|
    row = [values.size > 1 ? values : values[0]]
    j = 0
    while j < others.size
      row << others[j][i]
      j += 1
    end
    yield row
    i += 1
    nil
  end
  nil
end

# (Enumerable's zip of nothing gives its block each value itself, where an Array's gives it [x])
def __enumw_zip0(recv)
  recv.each_entry { |x| yield x }
  nil
end

# (=== asks no is_a? of the receiver's; the Array's own zip, a call the walk's rewrite leaves, reads each element as it
# comes to it and calls no each of a subclass's)
def __enumw_zip0_any(recv)
  if Array === recv
    recv.zip { |x| yield x }
  elsif Enumerable === recv
    recv.each_entry { |x| yield x }
  else
    recv.zip
  end
  nil
end

# (recv&.zip { })
def __enumw_zip0_safe(recv)
  return nil if recv.nil?
  __enumw_zip0_any(recv) { |x| yield x }
end

def __enumw_each_with_object(recv, memo)
  recv.each { |x| yield x, memo }
  memo
end

def __enumw_inject0(recv)
  first = true
  acc = nil
  recv.each do |*values|
    x = values.size > 1 ? values : values[0]
    if first
      acc = x
      first = false
    else
      acc = yield(acc, x)
    end
    nil
  end
  acc
end

def __enumw_inject1(recv, init)
  acc = init
  recv.each do |*values|
    x = values.size > 1 ? values : values[0]
    acc = yield(acc, x)
    nil
  end
  acc
end

# with_index's offset as the Integer that an Array walk's with_index makes of it
def __enumw_offset(off)
  # (a BasicObject has no nil? and no is_a?)
  return 0 if nil.equal?(off)
  return off if Integer === off
  n = 0
  [nil].each.with_index(off) { |_, i| n = i }
  n
end

def __enumw_one_offset(more)
  raise ArgumentError, "wrong number of arguments (given #{more.size + 1}, expected 0..1)"
end

# (the answer is the walk's own, as the Enumerator's each with a block gives
# it: collect's Array of the block's values, select's chosen elements)
def __enumw_with_index(recv, off = 0)
  # (a nil's `&.` walk answers nil, whatever the offset)
  i = nil.equal?(recv) ? 0 : __enumw_offset(off)
  recv.each do |x|
    r = yield x, i
    i += 1
    r
  end
end

# str.each_char.with_index { } (and each_line / each_byte / each_codepoint)
# with a block that breaks: the String's pieces walked with a counter, the
# String itself the answer when no break is taken (desugar's rewrite of the
# walk onto the piece array keeps the element types exact; a nil raises
# ahead of the offset and of a second one)
def __enumw_str_chars_with_index(str, off = 0, *more)
  str.each_char { } if str.nil?
  __enumw_one_offset(more) unless more.empty?
  i = __enumw_offset(off)
  str.each_char do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_str_lines_with_index(str, off = 0, *more)
  str.each_line { } if str.nil?
  __enumw_one_offset(more) unless more.empty?
  i = __enumw_offset(off)
  str.lines.each do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_str_bytes_with_index(str, off = 0, *more)
  str.each_byte { } if str.nil?
  __enumw_one_offset(more) unless more.empty?
  i = __enumw_offset(off)
  str.bytes.each do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_str_codepoints_with_index(str, off = 0, *more)
  str.each_codepoint { } if str.nil?
  __enumw_one_offset(more) unless more.empty?
  i = __enumw_offset(off)
  str.each_codepoint do |x|
    yield x, i
    i += 1
  end
  str
end

def __enumw_each_slice(recv, n)
  n = __enum_count_int(n)
  raise ArgumentError, "invalid slice size" if n <= 0
  buf = []
  recv.each do |*values|
    buf << (values.size > 1 ? values : values[0])
    r = nil
    if buf.size == n
      r = yield buf
      buf = []
    end
    r
  end
  yield buf unless buf.empty?
  recv
end

def __enumw_each_cons(recv, n)
  n = __enum_count_int(n)
  raise ArgumentError, "invalid size" if n <= 0
  buf = []
  recv.each do |*values|
    buf << (values.size > 1 ? values : values[0])
    buf.shift if buf.size > n
    r = nil
    r = yield buf.dup if buf.size == n
    r
  end
  recv
end

def __enumw_each_entry(recv)
  recv.each { |x| yield x; nil }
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
  n = __enum_count_int(n)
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

# str.each_char's Enumerator handed on to each_with_index, with_index,
# each_slice or each_cons, and from there to an answer that may come early:
# `s.each_char.each_with_index.find { }` -> `__strw_chain_find(s, 0, 0) { }`
# (desugar_str_chain_call). __strw_chain_walk walks s.each_char's block
# form and yields what the adapter would (kind 0: [c, i] from the offset k,
# 1: each_slice(k)'s groups, 2: each_cons(k)'s), and the answer leaves the
# walk, where the Enumerator's to_a made every character first. An element
# is yielded as one value, as the Enumerator's Enumerable methods pack it,
# so a block `|c, i|` takes the pair apart and `|x|` takes the pair.
def __strw_chain_walk(str, kind, k)
  if kind == 0
    i = k.nil? ? 0 : __enum_count_int(k)
    str.each_char do |c|
      yield [c, i]
      i += 1
    end
  elsif kind == 1
    n = __enum_count_int(k)
    raise ArgumentError, "invalid slice size" if n <= 0
    buf = []
    str.each_char do |c|
      buf << c
      if buf.size == n
        yield buf
        buf = []
      end
    end
    yield buf unless buf.empty?
  else
    n = __enum_count_int(k)
    raise ArgumentError, "invalid size" if n <= 0
    buf = []
    str.each_char do |c|
      buf.shift if buf.size == n
      buf << c
      yield buf.dup if buf.size == n
    end
  end
  nil
end

def __strw_chain_all(str, kind, k)
  __strw_chain_walk(str, kind, k) { |x| return false unless yield(x) }
  true
end

def __strw_chain_all_p(str, kind, k, pat)
  __strw_chain_walk(str, kind, k) { |x| return false unless pat === x }
  true
end

def __strw_chain_any(str, kind, k)
  __strw_chain_walk(str, kind, k) { |x| return true if yield(x) }
  false
end

def __strw_chain_any_p(str, kind, k, pat)
  __strw_chain_walk(str, kind, k) { |x| return true if pat === x }
  false
end

def __strw_chain_none(str, kind, k)
  __strw_chain_walk(str, kind, k) { |x| return false if yield(x) }
  true
end

def __strw_chain_none_p(str, kind, k, pat)
  __strw_chain_walk(str, kind, k) { |x| return false if pat === x }
  true
end

def __strw_chain_one(str, kind, k)
  seen = false
  __strw_chain_walk(str, kind, k) do |x|
    if yield(x)
      return false if seen
      seen = true
    end
  end
  seen
end

def __strw_chain_one_p(str, kind, k, pat)
  seen = false
  __strw_chain_walk(str, kind, k) do |x|
    if pat === x
      return false if seen
      seen = true
    end
  end
  seen
end

def __strw_chain_find(str, kind, k)
  __strw_chain_walk(str, kind, k) { |x| return x if yield(x) }
  nil
end

def __strw_chain_find_index(str, kind, k)
  j = 0
  __strw_chain_walk(str, kind, k) do |x|
    return j if yield(x)
    j += 1
  end
  nil
end

def __strw_chain_find_index_of(str, kind, k, obj)
  j = 0
  __strw_chain_walk(str, kind, k) do |x|
    return j if x == obj
    j += 1
  end
  nil
end

def __strw_chain_include(str, kind, k, obj)
  __strw_chain_walk(str, kind, k) { |x| return true if x == obj }
  false
end

def __strw_chain_first(str, kind, k)
  __strw_chain_walk(str, kind, k) { |x| return x }
  nil
end

def __strw_chain_first_n(str, kind, k, n)
  n = __enum_count_int(n)
  raise ArgumentError, "attempt to take negative size" if n < 0
  acc = []
  return acc if n == 0
  __strw_chain_walk(str, kind, k) do |x|
    acc << x
    return acc if acc.size == n
  end
  acc
end

def __strw_chain_take_while(str, kind, k)
  acc = []
  __strw_chain_walk(str, kind, k) do |x|
    return acc unless yield(x)
    acc << x
  end
  acc
end

# any?, all?, none? and one? with a Proc or a Method for the pattern
# (desugar_quant_callable_pattern): `pattern === element` calls it.
def __quantc_any(recv, pattern)
  found = false
  recv.each do |x|
    if pattern === x
      found = true
      break
    end
  end
  found
end

def __quantc_all(recv, pattern)
  result = true
  recv.each do |x|
    unless pattern === x
      result = false
      break
    end
  end
  result
end

def __quantc_none(recv, pattern)
  result = true
  recv.each do |x|
    if pattern === x
      result = false
      break
    end
  end
  result
end

def __quantc_one(recv, pattern)
  n = 0
  recv.each do |x|
    n += 1 if pattern === x
    break if n > 1
  end
  n == 1
end
