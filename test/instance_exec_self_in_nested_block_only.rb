# A block whose only use of self is inside a nested block is no runtime-self
# body: nested in one that is, it still reads the self it captured.
class Bag
  def initialize(items) = @items = items
  def each(&block)
    @items.each(&block)
    self
  end
end
module Runner
  def self.on(target, block) = target.instance_exec(&block)
end
class Builder
  def initialize = @out = []
  def out = @out
  def box(&block)
    Runner.on(self, block)
    nil
  end
  def group(&block)
    block.call
    nil
  end
  def text(s) = @out << s.to_s
  def rows(kind) = kind == 1 ? ["a", "b"] : Bag.new(["c", "d"])
  def paper(kind)
    box do
      text "head"
      group do
        rows(kind).each { |line| text line }
      end
    end
  end
end
class Counter
  def initialize = @n = 0
  def bump = @n += 1
  def n = @n
end
c = Counter.new
Runner.on(c, proc { bump })
puts c.n
b = Builder.new
b.paper(1)
b.paper(2)
puts b.out.inspect
