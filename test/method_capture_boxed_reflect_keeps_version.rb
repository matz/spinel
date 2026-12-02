# A Method taken from a boxed receiver and also asked about itself (owner,
# parameters, arity, source_location) holds the definition in effect where
# it is taken: a later def or prepend changes neither what it calls nor
# what it answers about itself.
module Layer
  def speak(*) = "L " + super
end
class Voice
  def speak(a) = "d#{a}"
end
class Bell
  def speak(x, y = 0) = "ring"
  def speak(x, y = 1, *z) = "ring2"
end

d = Voice.new
d = 2.5 if ARGV.size > 99
m = d.method(:speak)
b = [Bell.new, 1][ARGV.size]
mb = b.method(:speak)
class Voice
  def speak(a, b = 1) = "new"
end
p m.owner, m.parameters, m.arity, m.name, m.call(1)
p m.source_location[1], m.receiver.class
p mb.owner, mb.parameters, mb.call(1)

e = Voice.new
e = :sym if ARGV.size > 99
me = e.method(:speak)
class Voice
  prepend Layer
end
p me.owner, me.parameters, me.call(2), me.to_proc.call(3), e.speak(4)
x = e.method(:speak)
p x.owner, x.parameters, x.call(5)

# taken in a loop over values of several classes
[Voice.new, Bell.new].each do |v|
  mv = v.method(:speak)
  p [mv.owner, mv.arity, mv.call(6)]
end
