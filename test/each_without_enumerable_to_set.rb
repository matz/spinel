class Nums
  def initialize(*xs); @xs = xs; end
  def each; @xs.each { |x| yield x }; end
end
n = Nums.new(1, 2, 3)
p((n.to_set rescue $!.class))
