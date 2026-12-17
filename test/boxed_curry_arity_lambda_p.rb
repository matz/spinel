# arity and lambda? on a curried Proc held in a value that may be of
# another type.
def id(v) = v
id("s")
c = ->(a, b) { a + b }.curry
p((id(c).arity rescue $!.class))
p((id(c).lambda? rescue $!.class))
p id(c)[1][2]
p c.arity
pc = proc { |a, b| [a, b] }.curry
p((id(pc).arity rescue $!.class))
p((id(pc).lambda? rescue $!.class))
part = id(c)[10]
p((id(part).arity rescue $!.class))
p((id(part).lambda? rescue $!.class))
p((id(5).arity rescue $!.class))
p((id(5).lambda? rescue $!.class))
