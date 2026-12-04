# The block of select, map, reject and each_slice on a class that includes
# Enumerable runs as each element is yielded also where #each takes its
# block as a parameter and hands it on: to an Array's #each, to the
# children's #each, to another object of its class, or to itself.
class Fw
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
end
class Tree
  include Enumerable
  def initialize(v, *kids) = (@v = v; @kids = kids)
  def each(&block)
    puts "visit #{@v}"
    block.call(@v)
    @kids.each { |k| k.each(&block) }
  end
end
class Rec
  include Enumerable
  def initialize(n) = @n = n
  def each(&b)
    puts "rec #{@n}"
    b.call(@n)
    Rec.new(@n - 1).each(&b) if @n > 1
  end
end
class SelfRec
  include Enumerable
  def initialize(n) = @n = n
  def each(n = @n, &b)
    return if n == 0
    puts "self #{n}"
    yield n
    each(n - 1, &b)
  end
end
p Fw.new(1, 2, 3).select { |x| puts "blk #{x}"; x.odd? }
t = Tree.new(1, Tree.new(2), Tree.new(3, Tree.new(4)))
p t.map { |v| puts "map #{v}"; v * 10 }
t.each_slice(2) { |s| p s }
p Rec.new(3).reject { |x| puts "rej #{x}"; x == 2 }
p SelfRec.new(3).map { |x| puts "m #{x}"; x }
p t.sort, t.to_a
