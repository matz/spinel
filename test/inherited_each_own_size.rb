# a class that adds a size to the each it inherits: its each_slice and each_cons count from it
class Numerous
  include Enumerable
  def initialize(*list) = @list = list
  def each
    @list.each { |i| yield i }
    self
  end
end
class WithSize < Numerous
  def size = @list.size
end
class Below < WithSize; end
class Other < WithSize
  def size = 100
end
class Reader < Numerous
  attr_reader :size
  def initialize(*list)
    super
    @size = 7
  end
end
module Sized
  def size = 5
end
class Mixed < Numerous
  include Sized
end
class NeedsArg < Numerous
  def size(n) = n
end
class Hidden < Numerous
  private def size = 3
end
all = [Numerous, WithSize, Below, Other, Reader, Mixed, NeedsArg, Hidden]
p WithSize.new(1, 2, 3).each_slice(2).size, WithSize.new(1, 2, 3).each_cons(2).size
p Below.new(1, 2, 3).each_slice(2).size, Other.new(1).each_cons(2).size, Reader.new(1).each_slice(2).size
p Mixed.new(1).each_slice(2).size, Hidden.new(1).each_slice(2).size, Numerous.new(1, 2).each_slice(2).size
p WithSize.new(1, 2, 3).each_slice(2).to_a, Below.new(1, 2, 3).each_cons(2).to_a
p WithSize.new(1, 2, 3).each_slice(2)  .next
all.each { |k| next if k == NeedsArg; x = k.new(1, 2, 3); p [k, x.each_slice(2).size, x.each_cons(2).size, x.map.size] }
def w(x) = [x.each_slice(2).size, x.each_cons(2).size]
p w(WithSize.new(1, 2, 3)), w(Numerous.new(1, 2, 3))
x = WithSize.new(1, 2, 3, 4, 5)
p x.each_slice(2).with_index.to_a, x.each_slice(2).map(&:sum), x.each_with_index.size
class Endless < Numerous
  def size = Float::INFINITY
end
class NilSize < Numerous
  def size = nil
end
p w(Endless.new(1)), w(NilSize.new(1))

# ...and the walks that hand each an argument
class Steps
  include Enumerable
  def each(by = 1)
    yield by
    yield by * 2
  end
end
class SizedSteps < Steps
  def size = 2
end
p SizedSteps.new.each_with_index(5).size, SizedSteps.new.each_entry(5).size, Steps.new.each_entry(5).size
p SizedSteps.new.each_with_index(5).to_a, SizedSteps.new.each_entry(5).to_a

# a subclass that undefines the size has none again
class Gone < WithSize
  undef_method :size
end
class GoneSteps < SizedSteps
  undef_method :size
end
g = Gone.new(1, 2, 3)
p w(g), g.each_slice(2).to_a, GoneSteps.new.each_entry(5).size, GoneSteps.new.each_entry(5).to_a

# ...an attr_reader gives it back, and a size that needs an argument is asked all the same
class BackSteps < GoneSteps
  attr_reader :size
  def initialize = @size = 7
end
p BackSteps.new.each_slice(2).size, BackSteps.new.each_entry(5).size
class AsksArg < WithSize
  def size(n) = n
end
begin
  AsksArg.new(1, 2, 3).each_slice(2).size
rescue ArgumentError => e
  puts e.message
end

# ...as when the class itself adds one; a prepended size comes before the undef
class AddsArg < Numerous
  def size(n) = n
end
[-> { AddsArg.new(1).each_slice(2).size }, -> { AddsArg.new(1).each_cons(2).size }].each do |l|
  l.call
rescue ArgumentError => e
  puts e.message
end
module Seven
  def size = 7
end
class Prepended < WithSize
  undef_method :size
  prepend Seven
end
p w(Prepended.new(1, 2, 3))

# ...also where the class that undefines the size has an each of its own
class OwnBase
  include Enumerable
  def each
    yield 1
    yield 2
  end
end
class OwnSized < OwnBase
  def size = 2
end
class OwnGone < OwnSized
  undef_method :size
  def each
    yield 1
    yield 2
    yield 3
  end
end
class OwnGoneAgain < OwnGone
  def each = yield(4)
end
p OwnSized.new.each_slice(1).size, OwnGone.new.each_slice(1).size, OwnGone.new.each_cons(2).size
p OwnGone.new.each_slice(2).to_a, OwnGoneAgain.new.each_slice(1).size, OwnGoneAgain.new.each_slice(1).to_a
