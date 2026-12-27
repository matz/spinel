# A comparison or a class test of a yield kept in a local, in a method that
# also returns an Enumerator, called on a value that may be of two kinds.
class Bag
  def same
    return enum_for(:same) unless block_given?
    out = yield(2) == 1
    p out
  end

  def differs
    return enum_for(:differs) unless block_given?
    out = yield(2) != 1
    p out
  end

  def kind
    return enum_for(:kind) unless block_given?
    out = yield(2).is_a?(Integer)
    p out
  end
end

x = [1, Bag.new][ARGV.size + 1]
x.same { |v| v > 1 }
x.differs { |v| v > 1 }
x.kind { |v| v > 1 }
p x.same.next
