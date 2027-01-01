# The only conversion of the program is a Hash[x] whose x is known at run time.
class ByHash
  def to_hash = { a: 1 }
  def to_ary = [[:no, 0]]
end
class ByPairs
  def to_ary = [[1, 2]]
end

[ByHash.new, ByPairs.new, nil].each do |x|
  p Hash[x]
rescue ArgumentError => e
  puts e.message
end
