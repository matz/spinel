# curry of a Method of a builtin class counts its arguments, not the receiver
p 5.method(:+).curry.call(3), 5.method(:+).curry[3], 5.method(:+).curry(1)[4]
c = 5.method(:-).curry
p c[3], c.(1), c.arity, c.lambda?
p 5.method(:+).to_proc.curry[3]
p [1, 2, 3].method(:take).curry[2], "a".method(:==).curry["a"], "ab".method(:start_with?).curry(1)["a"]
p "abc".method(:sub).curry(2)["a"]["x"], [3].method(:push).curry(2)[4][5]
def msg
  p yield
rescue ArgumentError => e
  puts e.message
end
msg { 5.method(:+).curry(2) }
msg { 5.method(:+).curry(0) }
def add(a, b) = a + b
p method(:add).curry[1][2], method(:add).curry[1, 2]
msg { method(:add).curry(3) }
