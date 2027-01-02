# A find the program reopens is called by name with the arguments given
module Enumerable
  def find(*args) = [:find, args]
end
class K
  extend Enumerable
  def self.each
    yield 3
    yield 1
    self
  end
end
p K.send(:find), K.send(:find, 1, 2), K.method(:find).call(5)
