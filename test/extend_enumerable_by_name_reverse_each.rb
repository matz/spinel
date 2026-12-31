# reverse_each called by name on a class whose each takes keywords: no to_a, reverse or reverse_each of the program's
module Enumerable
  def to_a(*) = [:custom]
end
class Array
  def reverse = [:replacement]
end
class K
  extend Enumerable
  def self.each(by: 1)
    yield 3 * by
    yield 1, by
    yield
    self
  end
end
p K.send(:reverse_each) { |x| p x }
p K.send(:reverse_each, by: 2) { |x| p x }
