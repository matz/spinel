# A builder that keeps the first block's arity and picks by it for each block after: a block
# without parameters runs on its maker's self inside `new { |x| }`, on the builder inside `new { }`.

class Tags
  def initialize(&block)
    @out = []
    @arity = nil
    return unless block
    @arity = block.arity
    if @arity <= 0
      instance_eval(&block)
    else
      yield self
    end
  end
  attr_reader :out
  def insert(name, &block)
    @out << name
    if block
      @arity ||= block.arity
      if @arity <= 0
        instance_eval(&block)
      else
        yield(self)
      end
    end
    self
  end
  def row(*a, &b) = insert(:row, &b)
  def cell(*a) = @out << [:cell, a]
end
class Tags2 < Tags
  def cell(*a) = @out << [:cell2, a]
end
class Page
  def initialize = @t = 7
  def cell(*) = raise("page")
  def go(k)
    k.new { |x| x.row { x.cell(1, @t); x.cell(2) } }.out
  end
end
p Page.new.go(Tags)
p Page.new.go(Tags2)
p Tags.new { row { cell(3) } }.out
p Tags2.new { row { cell(3) } }.out
class Runner
  def run(&block)
    @arity ||= block.arity
    if @arity <= 0
      instance_eval(&block)
    else
      yield self
    end
  end
  def label = :tags
end
def label = :outer
t = Runner.new
t.run { |x| p x.label }
t.run { p label }
Runner.new.run { p label }
