# What a held Lazy's flat_map takes apart: an object with each and force, or with a to_ary.
class Pipe
  def each
    yield 7
    yield 8, 9
  end
  def force = raise("forced")
end
class Pair
  def initialize(v) = @v = v
  def to_ary = @v
end
def pipes(a) = a.lazy.flat_map { Pipe.new }
p pipes([1]).to_a, pipes([1, 2]).first(1)
def pairs(v) = [1].lazy.collect_concat { Pair.new(v) }
p pairs([1, [2]]).to_a, pairs(nil).to_a.size
begin
  pairs(3).to_a
rescue TypeError => e
  puts e.message
end
