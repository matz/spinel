# to_enum(:m) without a block in a method the program adds to Enumerable
# (activesupport's index_by and index_with), called on a Range or an Array:
# an Enumerator over m, with the size its block computes, whose each with a
# block runs m. A class that includes Enumerable takes it as before.
module Enumerable
  def index_by
    if block_given?
      result = {}
      each { |elem| result[yield(elem)] = elem }
      result
    else
      to_enum(:index_by) { size if respond_to?(:size) }
    end
  end

  def index_with(default = (no_default = true))
    if block_given?
      result = {}
      each { |elem| result[elem] = yield(elem) }
      result
    elsif no_default
      to_enum(:index_with) { size if respond_to?(:size) }
    else
      result = {}
      each { |elem| result[elem] = default }
      result
    end
  end
end
p (1..42).index_by.size
p (1..3).index_by.class
r = (1..3).index_by
p r.each { |i| i * 2 }
p [1, 2].index_by.to_a
w = %i[a b].index_with
p w.each { |k| k.to_s }
p %i[a b].index_with(0)
p %i[a b].index_with.size
e = [3, 4].index_by
p e.next, e.with_index.to_a
class Bag
  include Enumerable
  def initialize(*xs) = @xs = xs
  def each(&b) = @xs.each(&b)
end
p Bag.new(1, 2).index_by { |x| x + 1 }
p Bag.new(1, 2).index_by.to_a
# to_enum takes its arguments when it is called: an expression written in the
# method runs once, there, and not again as the Enumerator iterates
module Enumerable
  def pairs_with(extra)
    return to_enum(:pairs_with, extra.dup) unless block_given?
    each { |v| yield [v, extra.size] }
  end
  def ticks(box)
    return to_enum(:ticks, box.push(box.size)) unless block_given?
    each { |v| yield [v, box.size] }
  end
end
values = [1]
pe = [10, 20].pairs_with(values)
values << 2
p pe.to_a
tb = []
te = [10].ticks(tb)
p te.to_a, te.to_a, tb
# enumerators made from one site in a loop keep their own argument values
module Enumerable
  def pick(value = nil)
    if block_given?
      yield value
    else
      list = []
      i = 0
      while i < 2
        list << to_enum(:pick, i)
        i += 1
      end
      list
    end
  end
  def nested(x = 0, &block)
    return to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, to_enum(:nested, 1)))))))))))))))) unless block_given?
    each { |v| yield v }
  end
end
p (1..1).pick.map(&:to_a)
p [1].nested.class
# a private iterator of the module: to_enum reaches it
module Enumerable
  def exposed = hidden_enum

  private

  def hidden_enum
    return to_enum(:hidden_enum) unless block_given?
    each { |x| yield x }
  end
end
p [1, 2].exposed.to_a
