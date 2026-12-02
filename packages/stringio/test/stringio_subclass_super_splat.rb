# A StringIO subclass whose methods pass a rest parameter on to the native
# binding by super -- bare, spelled `super(*a)`, anonymous `*`, after a
# leading parameter -- and an initialize that does: the binding is chosen
# by the run-time count, as for a splat call on a StringIO
require "stringio"
class Loud < StringIO
  def gets(*a) = super&.upcase
  def read(*a) = super(*a).upcase
  def write(*) = super
end
class Lined < StringIO
  def initialize(*a)
    super
    @made = a.size
  end
  attr_reader :made
  def gets(sep, *a) = super&.reverse
end
class Spread < StringIO
  def initialize(*a) = super(*a)
  def puts(*a) = super
end

l = Loud.new(+"lo\nx,y\nzz")
p l.gets
p l.gets(",")
p l.gets(nil)
p l.gets
l.rewind
p l.read(2), l.read
l.rewind
p l.write("A", "B"), l.string

w = Lined.new(+"ab\ncd\n")
p w.made, w.gets("\n"), w.gets("\n", 1), w.gets("c")

s = Spread.new(+"")
s.puts("one", "two")
s.puts
p s.string

e = Spread.new
p e.string, Spread.new(+"r", "r").read

begin
  Loud.new(+"q").gets(1, 2, 3, 4)
rescue ArgumentError => ex
  p ex.message
end
begin
  Loud.new(+"q").gets("x", 1, nil)
rescue ArgumentError => ex
  p ex.message
end
