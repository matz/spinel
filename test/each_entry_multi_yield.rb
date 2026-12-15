# Enumerable#each_entry on a class whose #each yields several values hands
# them packed into an Array, as CRuby's does

class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield 3
    yield
    yield [4, 5]
  end
end
Pairs.new.each_entry { |x| p x }
p Pairs.new.each_entry.to_a
Pairs.new.each_entry { |a, b| p [a, b] }
p Pairs.new.to_a
