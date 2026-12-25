# A top-level def that a send reaches through an object takes the types of
# the send's arguments, as a class's own method does, also where a direct
# call gives it another type.
class Dog
  def woof(a) = [:woof, a]
end

def krab(a) = a
def none?(a) = a.nil? ? 1 : 2
def pair(a, b = 1) = [a, b]
def tagged(a, k: 2) = [a, k]
def literal(a) = a
def boxed(a) = a
def either(a) = a
def count(a) = a + 1

i = ARGV.size
p krab(3)
p Dog.new.send(["bark", "x"][i].reverse, [1])
p Dog.new.send(["bark", "x"][i].reverse, "s")

p none?(3)
p Dog.new.send(["non", "x"][i] + "e?", [1])
p Dog.new.__send__(["?enon", "x"][i].reverse, nil)

p pair(3)
p Dog.new.send(["riap", "x"][i].reverse, "s")
p Dog.new.send(["riap", "x"][i].reverse, "s", :b)

p tagged(3, k: 4)
p Dog.new.send(["deggat", "x"][i].reverse, 1.5, k: 5)

p literal(3)
p Dog.new.send(:literal, "s")

p boxed(4)
p Dog.new.send(["dexob", "x"][i].reverse, [[1], "b"][i])

# a receiver that may be of several classes
e = [Dog.new, 1][i]
p either(3)
p e.send(["rehtie", "x"][i].reverse, "s")
p e.send(["rehtie", "x"][i].reverse, [[1], "b"][i])

# a send whose names leave the def out
p Dog.new.send("wo#{["of", "x"][i]}", "s")
p count(4)

# defs only sends reach
def cased(a) = case a when Integer then a + 1 else a end
def down(a) = a.is_a?(Integer) && a > 0 ? down(a - 1) : a
def twice(a) = a * 2
p Dog.new.send(:cased, { a: 1 }), 5.send(["desac", "x"][i].reverse, true)
p [Dog.new, 1][i].send(:down, true)
p((Dog.new.send(:twice, :y) rescue $!.class), (nil.send(:twice, nil) rescue $!.class))
