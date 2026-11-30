# A Method taken from a boxed receiver holds the definition in effect where
# it is taken, as one taken from a typed receiver does: a later def or
# prepend does not change what it calls.
class Voice
  def speak = "d"
end
class Bell
  def speak = "ring"
  def speak = "ring2"
end
d = Voice.new
d = 2.5 if ARGV.size > 99
m = d.method(:speak)
b = [Bell.new, 1][ARGV.size]
mb = b.method(:speak)
class Voice
  def speak = "new"
end
p m.call, mb.call

module Layer
  def speak = "L " + super
end
e = Voice.new
e = :sym if ARGV.size > 99
me = e.method(:speak)
class Voice
  prepend Layer
end
p me.call, e.speak

# a value of no such class takes the method as before
f = [2.5, "ab"][ARGV.size]
mf = f.method(:to_s)
p mf.call
g = ["ab", Voice.new][ARGV.size]
p g.method(:upcase).call

# taken in a walk over a mixed Array
p [Voice.new, Bell.new, "x"].map { |v| v.respond_to?(:speak) ? v.method(:speak).call : v.method(:size).call }
