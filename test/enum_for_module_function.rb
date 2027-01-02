# `enum_for` in a module function, under a bare `module_function`, one that
# names the method and one over the def: the module's method, and the private
# copy an including class has, walk themselves.
module Plain
  module_function
  def go = mk.to_a
  def mk
    return enum_for(:mk) unless block_given?
    yield 7
  end
end
p Plain.go, Plain.mk.map { |x| x + 1 }, Plain.mk.next, Plain.mk
Plain.mk { |x| p x }

module Named
  def mk(n, k: 1)
    return to_enum(:mk, n, k: k) unless block_given?
    n.times { |i| yield i * k }
  end
  def two
    return enum_for(__method__) unless block_given?
    yield 1, 2
  end
  module_function :mk, :two
  module_function def three(*a)
    return enum_for(:three, *a) { a.size } unless block_given?
    a.each { |x| yield x }
  end
end
p Named.mk(3, k: 2).to_a, Named.two.to_a, Named.three(4, 5).size, Named.three(4, 5).to_a
class C
  include Named
  def run = [mk(2).to_a, two.map { |a, b| b }, three(9).to_a]
end
p C.new.run
begin; C.new.mk(1); rescue NoMethodError => e; puts e.message.sub(/#<.*>/, "obj"); end

module Mixed
  module_function
  def a = 1
  private
  def b
    return enum_for(:b) unless block_given?
    yield 3
  end
  public
  def c
    return enum_for(:c) unless block_given?
    yield 4
  end
end
class D; include Mixed; def r = b.to_a; end
p D.new.r, D.new.c.to_a, Mixed.a

module Pairs
  module_function
  def each_pair_of(list)
    return enum_for(:each_pair_of, list) unless block_given?
    list.each_slice(2) { |x, y| yield x, y }
  end
end
p Pairs.each_pair_of([1, 2, 3, 4]).to_a, Pairs.each_pair_of(%w[a b]).with_index.to_a
p Pairs.to_enum(:each_pair_of, [5, 6]).to_a
e = Pairs.each_pair_of([1, 2])
p e.next, (begin; e.next; rescue StopIteration; :stop; end), e.inspect
