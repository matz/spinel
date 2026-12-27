# A comparison or a negation of a yield, kept in a local, in a method two
# sites splice: an Enumerator's own block, whose value is boxed, and one
# whose value is not. Each site boxes the plain true or false it computes
class Bag
  def initialize(a) = @data = a

  def select!
    return enum_for(:select!) unless block_given?
    kept = []
    begin
      i = 0
      while i < @data.size
        x = @data[i]
        out = !yield(x)
        kept << x unless out
        i += 1
      end
    ensure
      i = 0
    end
    @data = kept
    self
  end

  def tests
    return enum_for(:tests) unless block_given?
    eq = yield(3) == 3
    ne = yield(3) != 3
    lt = yield(3) < 3
    ge = yield(3) >= 3
    is = yield(3).is_a?(Integer)
    bt = yield(3).between?(1, 5)
    ord = yield(3) <=> 4
    [eq, ne, lt, ge, is, bt, ord]
  end
  attr_reader :data
end

def pick(events)
  events.select! { |e| !(e == :a) }
  events
end
p pick([:a, :b])
p pick(Bag.new([:a, :b])).data

boxed = [Bag.new([1]), 1][0]
p boxed.tests { |v| v == 9 ? 0 : 3 }
p boxed.tests { |v| v + 0.5 }
p boxed.select! { |v| v == 2 ? "s" : nil }.data

require "set"
def drop(events)
  events.select! { |e| !(e == :a) }
  events.reject! { |e| e == :c }
  events
end
p drop([:a, :b, :c])
p drop(Set.new([:a, :b, :c])).to_a
