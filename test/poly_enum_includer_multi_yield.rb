class Picker
  def initialize(xs) = @xs = xs
  def select(&blk) = [:picker]
  def map(&blk) = [:pm]
  def find(&blk) = :pf
end
class Pairs
  include Enumerable
  def each
    yield 1, 2
    yield 3, 4
    self
  end
end
class Box
  def initialize(v) = @v = v
  def get = @v
end
[Pairs.new, Picker.new(1)].each do |v|
  b = Box.new(v).get
  p b.select { |x| true } if b.is_a?(Pairs) || true
  p b.map { |x| x }
  p b.find { |x| true }
end
