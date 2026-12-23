# A forwarded select with a block reaches an Array's, an Enumerable includer's and a Range's own select, with no select in the program
class Object
  def try_bang(*a, &b) = __send__(*a, &b)
end

class Coll
  include Enumerable
  def each
    yield 1
    yield 2
  end
end

nm = ARGV.empty? ? :select : :x
p [3, 1, 2].try_bang(nm) { |x| x.odd? }
p Coll.new.try_bang(nm) { |x| x > 1 }
p (1..3).try_bang(nm) { |x| x > 1 }
p({a: 1, b: 2}.try_bang(nm) { |k, v| v > 1 })
p [4, 5].each.try_bang(nm) { |x| x > 4 }.to_a
