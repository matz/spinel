# A mark that no other value equals: a BasicObject with a method or two of its own.
module Marks
  NONE = BasicObject.new
  def NONE.inspect = "<NONE>"
  def NONE.twice(x) = x * 2

  OTHER = ::BasicObject.new

  def self.none?(v) = NONE.equal?(v)
end

p Marks::NONE
p Marks::NONE.twice(4), Marks::NONE == Marks::NONE, Marks::NONE == 5, Marks::NONE != 5, !Marks::NONE
p Marks.none?(Marks::NONE), Marks.none?(Marks::OTHER), Marks.none?(nil)
p BasicObject === Marks::NONE, Object === Marks::NONE, Marks::NONE.__id__ == Marks::NONE.__id__

def raised
  yield
rescue NoMethodError => e
  e.name
end
p raised { Marks::NONE.class }, raised { Marks::NONE.nil? }, raised { Marks::OTHER.inspect }

def tagged(text)
  mark = BasicObject.new
  def mark.text=(t)
    @text = t
  end
  def mark.text = @text
  mark.text = text
  mark
end
p tagged("a").text, tagged(5).text

found = [1, Marks::NONE, 2].index { |v| Marks::NONE.equal?(v) }
p found
h = { a: Marks::NONE }
p h.fetch(:a).twice("ab"), h.key?(:a)

wrapped = (BasicObject.new)
def wrapped.foo = 1
wrapped_recv = ((::BasicObject).new)
def wrapped_recv.bar = 2
WRAPPED = (::BasicObject.new)
def WRAPPED.baz = 3
p wrapped.foo, wrapped_recv.bar, WRAPPED.baz, BasicObject === wrapped, Object === wrapped
