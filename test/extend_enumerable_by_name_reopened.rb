# An Enumerable walk the program reopens keeps its own answer when called by name
module Enumerable
  def each_entry(*a)
    each(*a) { |x| yield x }
    :custom
  end
end
class K
  extend Enumerable
  def self.each
    yield 3
    yield 1
    self
  end
end
p K.method(:each_entry).call { |x| p x }
p K.send(:each_entry) { |x| p x }
p K.send(:each_with_index) { |x, i| p [x, i] }
p K.send(:each_slice, 1) { |x| p x }
