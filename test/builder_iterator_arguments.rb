class Builder
  attr_reader :out

  def initialize(&block)
    @out = []
    @arity = block.arity
    @arity <= 0 ? instance_eval(&block) : yield(self)
  end

  def method_missing(name, *args)
    @out << [name, args]
  end
end

class Page
  def build(n)
    Builder.new do
      n.times { |i| item(i) }
    end
  end
end

p Page.new.build(2).out
