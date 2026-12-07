# A block's lone `|*r|` takes every value of a step that yielded several
# (an Enumerator over a method that yields two) and one Array element whole,
# when the receiver may be either.
class Pairs
  def each_pair_v
    return to_enum(:each_pair_v) unless block_given?
    yield 3, 4
    yield 5, 6
  end
end
g = Pairs.new.each_pair_v
g = [nil] if ARGV.size > 99
p g.map { |*r| r }
p g.select { |*r| r[1] == 6 }

h = [[1, 2], [3]]
h = Pairs.new.each_pair_v if ARGV.size > 99
p h.map { |*r| r }

a = [[1, 2], 7]
p a.map { |*r| r }
p a.each { |*r| p r }
