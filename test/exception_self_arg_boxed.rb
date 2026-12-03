# Exception#exception(arg) answers the receiver when arg is the receiver
# itself, also when arg is held in a value of more than one type (read
# out of a mixed Array, or answered by a method that may answer another
# class); anything else is the message of a copy.

e = RuntimeError.new("x")
p e.exception(e).equal?(e)
p e.exception([e, 1][0]).equal?(e)
def id(v) = v
id("x")
p e.exception(id(e)).equal?(e)
f = e.exception([1, e][0])
p f.equal?(e), f.message, f.class
g = e.exception([nil, e][0])
p g.equal?(e), g.message
h = e.exception(:sym)
p h.message, h.equal?(e)
o = ArgumentError.new("o")
q = e.exception([o, 1][0])
p q.equal?(e), q.equal?(o), q.message, q.class
class MyErr < StandardError
  def initialize(m = "my") = super
end
m = MyErr.new
p m.exception([m, 2][0]).equal?(m)
p m.exception([2, m][0]).message
p RuntimeError.new("t").exception([3, 4][0]).message

# a receiver held in a value of more than one type
x = e
x = nil if ARGV.size > 99
p x.exception(x).equal?(e)
p x.exception([e, 1][0]).equal?(e)
p x.exception(e).equal?(e)
p x.exception("m").equal?(e)
y = e
y = 5 if ARGV.size > 99
p y.exception(y).equal?(e)
p y.exception([e, 1][0]).equal?(e)
p y.exception([2, 1][0]).message
