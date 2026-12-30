# A tag builder made without a block and called from outside: `b.top { mid.low }`. The block goes to the builder's
# method_missing, which instance_evals it, so `mid` is the builder's and `low` its decorator's.
class Decorator
  def initialize(builder) = @builder = builder

  def method_missing(name, *args, &block)
    @builder.out[-1] += ".#{name}#{args.join}"
    return @builder.insert("in", &block) if block
    self
  end

  def respond_to_missing?(name, all = false) = true
end

class Builder
  attr_reader :out

  def initialize = @out = []

  def method_missing(name, *args, &block) = insert("#{name}#{args.join}", &block)

  def respond_to_missing?(name, all = false) = true

  def insert(name, &block)
    @out << name
    instance_eval(&block) if block
    Decorator.new(self)
  end
end

b = Builder.new
b.top { mid.low }
b.top do
  x = mid("a")
  x.low
  2.times { |i| item(i).odd_one(i) }
  outer.deep { leaf.green }
end
puts b.out

def fill(b) = b.page { head_line.big; self }

p fill(Builder.new).class
