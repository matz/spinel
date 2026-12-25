# A top-level return that is not taken leaves the methods a builtin's block
# call uses in place, in every statement after it.
p [3, 1].partition { |x| x > 1 }
return if ARGV.size > 9
p [3, 1, 2].partition { |x| x > 1 }
p [1, 2, 3].group_by { |x| x.odd? }
p [1, 2, 4].chunk_while { |a, b| b == a + 1 }.to_a

def split(list) = list.partition { |x| x.size > 1 }
p split(["a", "bc"])

class Bag
  include Enumerable
  def each
    yield 5
    yield 6
  end
end
p Bag.new.partition { |x| x > 5 }
return
p [1].partition { |x| x }
