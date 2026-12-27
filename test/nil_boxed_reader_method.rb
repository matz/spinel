# A method of a reopened NilClass on an attr_reader of a boxed receiver, whose
# slot is nil in one object and holds an object, an Array or a Hash in another.
class NilClass
  def num = :nil_num
  def label = 7
  def size = 0
  def first = "nil first"
  def tag(x) = [:nil, x]
end

class Pt
  def num = 3
  def label = "pt"
  def tag(x) = [:pt, x]
end

class Q
  attr_reader :pt, :list, :hash
  def initialize(i)
    @pt = i > 0 ? Pt.new : nil
    @list = i > 0 ? [1, 2] : nil
    @hash = i > 0 ? { a: 1 } : nil
  end
end

class Both
  attr_reader :pt, :list, :hash
  def initialize
    @pt = Pt.new
    @list = [5]
    @hash = {}
  end
end

[Q.new(0), Q.new(1), Both.new].each do |h|
  p h.pt.num, h.pt.label, h.pt.tag(1)
  p h.list.size + 1, h.list.first, h.hash.size
  p h.pt&.num
  x = h.pt.num
  puts "#{x} #{x.class}"
end
