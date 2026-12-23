class Kept
  attr_accessor :items if ARGV.empty?
  def initialize(v) = @items = v
end
S = Struct.new(:w)
k = Kept.new([1])
s = S.new(k.items)
s.w << [5]
p k.items
