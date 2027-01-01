# spinel: reject-unsupported: a prepended module's method of the name calls super
module Wrapper
  def probe(...) = [:wrapped, super(...)]
end

class Example
  def probe(a, b, c) = block_given? ? a : c

  def self.change
    define_method(:probe) { |a, b, c| a + b + c }
  end

  prepend Wrapper
end

obj = Example.new
p obj.probe(1, 2, 3)
Example.change
p obj.probe(1, 2, 3)
