# Hash#to_s and Array#to_s of a builtin subclass whose own subclass defines
# to_s, passed on as an argument.
class Opts < Hash
  def inspect
    "#<#{self.class.name} #{super}>"
  end
end

class Inherited < Opts
  def to_s
    to_h.to_s
  end
end

def same(expected, actual)
  puts(expected == actual ? "same" : "diff #{expected.inspect} #{actual.inspect}")
end

object = Opts.new
same "{}", object.to_s
object[:one] = 1
same({ one: 1 }.inspect, object.to_s)
p object.to_s.length
p Inherited.new.to_s

plain = Hash.new
plain[:a] = 2
same "{a: 2}", plain.to_s

class Lst < Array
  def inspect = "#<Lst #{super}>"
end

class Lst2 < Lst
  def to_s = to_a.to_s
end

list = Lst.new
same "[]", list.to_s
list << 1
same [1].inspect, list.to_s
p Lst2.new.to_s

class Mix < Array
  def inspect = "#<Mix #{super}>"
end

class Mix2 < Mix
  def to_s = "l2"
end

def takes(s) = [s, s.length, s.class]

mixed = Mix.new
mixed << 1 << "x"
p takes(mixed.to_s)
p takes(Mix2.new.to_s)
