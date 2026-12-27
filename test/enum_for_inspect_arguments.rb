# The Enumerator of enum_for(:m, ...) in m inspects as the call, its arguments read once
def noisy(x)
  puts "noisy #{x}"
  x
end
class T
  def pairs(a, b)
    return enum_for(:pairs, noisy(a), noisy(b)) unless block_given?
    yield a
    yield b
  end
  def one(a)
    return to_enum(:one, a + 1) unless block_given?
    yield a
  end
  def lst(a)
    return to_enum(__method__, a) unless block_given?
    a << 9
    yield a
  end
  def kw(a, k: 1)
    return to_enum(:kw, a, k: k) unless block_given?
    yield a + k
  end
  def sp(*r)
    return to_enum(:sp, *r) unless block_given?
    r.each { |x| yield x }
  end
  def inspect = "#<T>"
end
t = T.new
e = t.pairs(1, 2)
puts "made"
p e
p e.to_a
p e.next
p t.one(3), t.one(3).to_a
p t.lst([1]), t.lst([1]).to_a
p t.kw(1, k: 4).to_a
p t.sp, t.sp(1), t.sp(1, "b", :c), t.sp(1, 2).to_a
p t.enum_for(:pairs, 3, [4]), t.enum_for(:one, 3)
p t.enum_for(:pairs, noisy(3), noisy(4)).to_a
class P
  def foo(&b)
    return enum_for(:foo) unless b
    b.call(1); b.call(2)
  end
  def inspect = "PP"
end
p P.new.foo
class R < Range
  def foo(&b)
    return enum_for(:foo) { 5 } unless b
    b.call(1); b.call(2)
    self
  end
end
e = R.new("a", "c").foo
p e, e.size, e.to_a, e.next
class A < Array
  def foo(&b)
    return enum_for(:foo) unless b
    b.call(1); b.call(2)
  end
end
p A.new([1]).foo
