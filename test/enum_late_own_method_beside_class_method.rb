# An Enumerable name a class defines after its objects are made, and another class has as a method of its own: each
# object answers by its class and by what has been defined.
class Spec; def self.flat_map(*a, &b) = [1, 2].flat_map(&b); end
module Sh
  private
  def inter(e, s)
    e.flat_map { |x| [x, s] }.slice(0...-1)
  end
end
class Base; include Sh; def initialize(*a) = @a = a; end
class Sub < Base
  include Enumerable
  def each(*args, &block) = @a.each(*args, &block)
  def each_ex(s = false)
    return to_enum(:each_ex, s) unless block_given?
    @a.each_with_index { |x, i| yield x, i }
  end
end
class Q; include Sh; def go(e) = inter(e, "|"); end
class S0 < Sub; def k0 = 0; end
class S1 < Sub; def k1 = 1; end
class S2 < Sub; def k2 = 2; end
L = [S0.new(1, 2), S1.new(1, 2), S2.new(1, 2), [1, 2], {a: 1}, 3]
def pick(i) = L[i]
p Q.new.go(pick(0))
class Sub
  def flat_map(s = false, &block)
    case block && block.arity
    when nil then each_ex(s).to_a
    when 2 then each_ex(s).map(&block)
    else each_ex(s).map { |x| block.call(x) }
    end
  end
end
p Q.new.go(pick(1)), Q.new.go(L[3]), Q.new.go([4, 5])
p Q.new.go([Spec, 1][0])
