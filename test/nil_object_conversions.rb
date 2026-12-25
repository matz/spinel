# nil's own conversions and boolean operators on an object that may be nil, whose class has none of them
def v(x) = x
class C; end
v(C.new)
def arg
  puts "arg"
  1
end
def t
  yield
rescue NoMethodError => e
  [e.message, e.args, e.name]
end
p t { v(nil).to_a }
p t { v(C.new).to_a }
p t { v(nil).to_h }
p t { v(C.new).to_h }
p t { v(nil).to_i + 2 }
p t { v(C.new).to_i }
p t { v(nil).to_f }
p t { v(C.new).to_f }
p t { v(nil).to_c }
p t { v(C.new).to_c }
p t { v(nil).to_r }
p t { v(C.new).to_r }
p t { v(nil).rationalize }
p t { v(nil).rationalize(arg) }
p t { v(C.new).rationalize(arg) }
p t { v(nil) & arg }
p t { v(C.new) & arg }
p t { v(nil) | arg }
p t { v(C.new) | arg }
p t { v(nil) ^ nil }
p t { v(C.new) ^ false }
a = [v(nil), v(C.new)]
p t { a[0].to_a }, t { a[1].to_a }
# a class with its own method of the name keeps it
class D
  attr_reader :to_a
  def initialize = @to_a = 4
  def to_i = 7
end
def w(x) = x
p w(D.new).to_a, w(D.new).to_i
class P; end
class Q < P
  def to_h = {q: 1}
end
def u(x) = x
u(P.new)
p u(Q.new).to_h, u(nil).to_h
