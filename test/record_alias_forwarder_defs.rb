# A record class's `class << R; alias saved []` is R's own singleton method,
# a forwarder to new that a call, a send, a visibility word and a later
# alias reach as they reach any of R's class methods.

# A def on Struct answers before the alias is made, the alias after it.
def Struct.saved(x) = x + 20
R = Struct.new(:x)
k = R
p k.saved(1)
class << R
  alias saved []
end
k = [1, 2].each if false
p R.saved(2).x

# A send through a value that may be a Range in code that does not run.
Entry = Data.define(:value)
class << Entry
  alias saved []
end
def build(k)
  p k.send(:saved, 5)
end
build(Entry)
Point = Struct.new(:x)
class << Point
  alias saved []
end
build(1..3) if ARGV.size > 99
p Point.saved(7)

# `alias new []` ahead of a def of `[]`: new is the old `[]`.
Row = Struct.new(:value)
class << Row
  alias new []
  def [](value) = :override
end
k = Row
k = nil if ARGV.size > 99
p k.new(2)
p Row[3]

# A public_send in the singleton class body of a name nothing makes.
Cell = Struct.new(:x)
class << Cell
  p Cell.public_send(:kept, 4)
rescue NoMethodError => e
  p e.name
end

# The visibility words ahead of the alias, and an explicit receiver's.
Box = Struct.new(:x)
class << Box
  private :[]
  alias hidden []
end
p((Box.hidden(1) rescue :private))
Base = Struct.new(:x)
class << Base
  alias held []
end
Base.private_class_method(:held)
p((Base.held(1) rescue :private))
p Base.public_class_method(:held)
p Base.held(2).x
