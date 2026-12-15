# A program that reopens Hash or Range with a sort or a zip that takes a
# block: a boxed receiver that is an Array runs the builtin with the block,
# and one that is a Hash or a Range runs the program's method.
class Hash
  def sort(&b) = [:own_hash_sort, size]
  def zip(o, &b) = :own_hash_zip
end
class Range
  def zip(o, &b) = :own_range_zip
end

xs = [[3, 1, 2], { a: 1 }, (1..3)]
p xs[0].sort { |a, b| b <=> a }
p xs[1].sort { |a, b| b <=> a }
p xs[2].sort { |a, b| b <=> a }
p xs[0].sort
p [3, 1, 2].sort { |a, b| b <=> a }
xs[0].zip([7, 8, 9]) { |a, b| p [a, b] }
p xs[1].zip([1]) { |a, b| a }
p xs[2].zip([1]) { |a, b| a }

r = xs[0].sort { |a, b| b <=> a }
p r.first, r.size

def srt(v) = v.sort { |a, b| b <=> a }
p srt([1, 2]), srt({ b: 2 }), srt(["a", "b"])
