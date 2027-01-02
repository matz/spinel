# A tally that runs before the program reopens it counts past the Hash's class's own methods too
class Sub < Hash
  def []=(k, v)
    super(k, v * 10)
  end
  def fetch(*) = 100
end
def count(e) = e.tally(Sub.new)
p count([1, 1]), count(4..5)
module Enumerable
  def tally(h = nil) = [:mine, h]
end
p count(4..5)
