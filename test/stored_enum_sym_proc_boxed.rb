# each(&:sym), map(&:sym) and each { |*r| } on an Enumerator held in a
# local that a reopened Array's to_enum made (activesupport's
# extract_enumerator.each(&:odd?)): the block takes one value per step.
# An Enumerator of a program class that yields two values takes both.
class Array
  def odds
    return to_enum(:odds) unless block_given?
    select { |x| yield(x) }
  end
end
e = [1, 2, 3].odds
p e.each(&:odd?)
p e.each { |*r| r.first.odd? }
p e.map(&:succ)
class Pairs
  def each_pair_v
    return to_enum(:each_pair_v) unless block_given?
    yield 1, 2
    yield 3, 4
  end
end
g = Pairs.new.each_pair_v
p g.map(&:+), g.map { |*r| r }, g.to_a
