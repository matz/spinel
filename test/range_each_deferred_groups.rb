class Range
  undef each
end
groups = (1..3).chunk_while { |a, b| a == b + 1 }
indexed = (1..3).each_with_index
memo = :saved
pairs = (1..3).each_with_object(memo)
memo = :later
class Range
  def each
    yield 9
    yield 8
    yield 4
  end
end
p groups.to_a, indexed.to_a, pairs.to_a, memo
