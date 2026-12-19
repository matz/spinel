# A Method taken from a receiver that raises first (an undefined `a`), and a
# Range's initialize called through its Method (FrozenError), each as the
# value a block hands to `yield` inside an Array literal.
def t
  [(r = yield)]
rescue => e
  p e.class
end

t { a.method(:initialize).call([7]) }
t { (1..2).method(:initialize).call(1, 3) }
p t { 5 }

def u
  [(r = yield)]
rescue => e
end
p u { a.method(:initialize).call([7]) }
p u { (1..2).method(:initialize).call(1, 3) }

begin
  m = nil.method(:to_a)
  p m.call
rescue => e
  p e.class
end
