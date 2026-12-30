# An instance made before the class's initialize is written, by a name only the run or an alias tells.
Entry = Data.define(:x)
def Entry.wrap = send(:saved, 2)
class << Entry
  alias_method :saved, :[]
end
p Entry.wrap.x
class Entry
  def initialize(x:) = super(x: x * 2)
end
p Entry.wrap.x
data = Entry
p data.send(:saved, 4).x
class Foo
  attr_reader :v
  def self.make = send(NAME)
end
NAME = :new
a = Foo.make
p a.v
class Foo
  def initialize = @v = 5
end
p Foo.make.v
k = Foo
p k.public_send(:new).v
