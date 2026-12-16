# any?, all?, none? and one? with no block (or with a pattern) on an
# Enumerator: each element's truth, or the pattern's === of it, pulled
# only until the answer is known.
class Tree
  def initialize(kids) = @kids = kids

  def each_node(&block)
    return to_enum(:each_node) unless block
    @kids.each { |k| yield k }
    self
  end

  def specs
    return enum_for(:specs) unless block_given?
    each_node { |n| yield n if n > 1 }
    nil
  end
end
p Tree.new([1, 2]).specs.any?
p Tree.new([1]).specs.any?
p Tree.new([1, 2, 3]).specs.one?
p Tree.new([1, 2]).specs.all?(Integer)

p [1, 2].each.any?
p [nil, false].each.any?
p [1, nil].each.all?
p [nil, false].each.none?
p [1, 2].each.none?
p [nil, 3].each.one?
p [3, 4].each.one?
p [3, nil].each.one?
p [nil, false].each.one?
p [nil, 3].each.one?(nil)
p [1, "a", :b].each.one?(String)
p({ a: nil, b: 3 }.each_value.one?)
p (1..3).each.one?(2)
p [1, "a", :b].each.any?(String)
p [1, 2, 3].each.all?(1..3)
p %w[ab cd].each.none?(/z/)
p [[1, 2]].each_with_index.any?(Array)

class Noisy
  def each_val
    return to_enum(:each_val) unless block_given?
    [nil, 1, 2, 3].each { |x| puts "pull #{x.inspect}"; yield x }
  end
end
p Noisy.new.each_val.any?
p Noisy.new.each_val.all?
p Noisy.new.each_val.one?

gen = Enumerator.new { |y| n = 0; loop { y << (n += 1) } }
p gen.any?(5..)
p Enumerator.new { |y| y << nil; y << 3 }.one?
