# A wrapper whose value can be the falsy left operand of `&&`, a nil from an
# `if` or `unless` with no else, or the falsy right of `||`, is no
# write_nonblock result: the guarded read of its value is not an Integer.
class Writer
  def initialize(io)
    @io = io
  end

  def and_marker(flag) = flag && :wait_writable
  def and_write(flag, b) = flag && @io.write_nonblock(b, exception: false)
  def or_marker(flag) = flag || :wait_writable
  def kw_and(flag)
    flag and return :wait_readable
    3
  end

  def if_write(flag, b)
    @io.write_nonblock(b, exception: false) if flag
  end

  def unless_write(flag, b)
    @io.write_nonblock(b, exception: false) unless flag
  end

  def index_or_marker(wait, xs, i) = wait ? :wait_writable : xs[i]
  def hash_or_marker(wait, h, k) = wait ? :wait_writable : h[k]
  def nested_and(flag) = (flag ? [1].rindex(2) : 1) && :wait_writable

  def cond_local(wait, set)
    value = 2 if set
    wait ? :wait_writable : value
  end

  def while_local(wait, n)
    i = 0
    while i < n
      value = 3
      i += 1
    end
    wait ? :wait_writable : value
  end

  def each_local(wait, xs, set)
    value = 1 if set
    xs.each { |x| value = x }
    wait ? :wait_writable : value
  end

  def returns_and(flag)
    return flag && :wait_writable if flag.nil?
    4
  end
end

def show(value) = value.inspect

def guard_and(w, flag)
  result = w.and_marker(flag)
  return "w" if result == :wait_writable
  show(result)
end

def guard_and_write(w, flag, io)
  result = w.and_write(flag, "ab")
  return "w" if result == :wait_writable
  show(result)
end

def guard_or(w, flag)
  result = w.or_marker(flag)
  return "w" if result == :wait_writable
  show(result)
end

def guard_kw(w, flag)
  result = w.kw_and(flag)
  return "r" if result == :wait_readable
  show(result)
end

def guard_if(w, flag)
  result = w.if_write(flag, "ab")
  return "w" if result == :wait_writable
  show(result)
end

def guard_unless(w, flag)
  result = w.unless_write(flag, "ab")
  return "w" if result == :wait_writable
  show(result)
end

def guard_return(w, flag)
  result = w.returns_and(flag)
  return "w" if result == :wait_writable
  show(result)
end

def guard_index(w, wait, xs, i)
  result = w.index_or_marker(wait, xs, i)
  return "w" if result == :wait_writable
  show(result)
end

def guard_hash(w, wait, h, k)
  result = w.hash_or_marker(wait, h, k)
  return "w" if result == :wait_writable
  show(result)
end

def guard_nested(w, flag)
  result = w.nested_and(flag)
  return "w" if result == :wait_writable
  show(result)
end

def guard_cond(w, wait, set)
  result = w.cond_local(wait, set)
  return "w" if result == :wait_writable
  show(result)
end

def guard_while(w, wait, n)
  result = w.while_local(wait, n)
  return "w" if result == :wait_writable
  show(result)
end

def guard_each(w, wait, xs, set)
  result = w.each_local(wait, xs, set)
  return "w" if result == :wait_writable
  show(result)
end

r, io = IO.pipe
w = Writer.new(io)
puts guard_and(w, false)
puts guard_and(w, true)
puts guard_and_write(w, false, io)
puts guard_and_write(w, true, io)
puts guard_or(w, nil)
puts guard_or(w, 7)
puts guard_kw(w, false)
puts guard_kw(w, true)
puts guard_if(w, false)
puts guard_if(w, true)
puts guard_unless(w, true)
puts guard_unless(w, false)
puts guard_return(w, nil)
puts guard_return(w, 1)
puts guard_index(w, false, [1, 2], 5)
puts guard_index(w, false, [1, 2], 1)
puts guard_index(w, true, [1, 2], 1)
puts guard_hash(w, false, { 1 => 3 }, 2)
puts guard_hash(w, false, { 1 => 3 }, 1)
puts guard_hash(w, true, { 1 => 3 }, 1)
puts guard_nested(w, true)
puts guard_nested(w, false)
puts guard_cond(w, false, false)
puts guard_cond(w, false, true)
puts guard_cond(w, true, false)
puts guard_while(w, false, 0)
puts guard_while(w, false, 2)
puts guard_while(w, true, 0)
puts guard_each(w, false, [], false)
puts guard_each(w, false, [4], false)
puts guard_each(w, false, [], true)
puts guard_each(w, true, [], false)
