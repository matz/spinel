# zip through a SimpleDelegator, in a program where a class extends Enumerable (and so has a zip)
require "delegate"
class Own
  extend Enumerable
  def self.each = yield(7)
end
class List < SimpleDelegator; end
p List.new([3, 4]).zip([5, 6])
p List.new(1..2).zip([5, 6], [7, 8])
p SimpleDelegator.new({ a: 1 }).zip([5])
