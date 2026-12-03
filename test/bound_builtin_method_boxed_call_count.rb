# A bound builtin's Method called boxed (out of an Array, or from a local
# that may also hold nil) with a count other than its one-argument form
# answers as the builtin does: push of several values or none, [] of a
# start and a length, []= of a start, a length and a value, and a count
# the builtin cannot take is its ArgumentError.

def arity_error
  yield
  puts "no raise"
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

a = [1, 2]
[a.method(:push)][0].call(8, 9)
p a
[a.method(:push)][0].call
p a
m = a.method(:push)
m = nil if ARGV.size > 99
m.call(3, 4, 5)
p a

s = ["x"]
[s.method(:push)][0].call("y", "z")
p s

b = [10, 20, 30]
p [b.method(:[])][0].call(0, 2)
p [b.method(:[])][0].call(1)
p [b.method(:[])][0].call(7)
arity_error { [b.method(:[])][0].call }
arity_error { [b.method(:[])][0].call(1, 2, 3) }

w = ["a", "b", "c"]
p [w.method(:[])][0].call(1, 2)

c = [10, 20, 30]
[c.method(:[]=)][0].call(0, 2, 7)
p c
[c.method(:[]=)][0].call(1, 5)
p c
[c.method(:[]=)][0].call(0..0, 4)
p c
arity_error { [c.method(:[]=)][0].call(0) }
arity_error { [c.method(:[]=)][0].call(0, 1, 2, 3) }

arity_error { [method(:String)][0].call(1, 2) }
arity_error { [b.method(:at)][0].call(1, 2) }
arity_error { [1.method(:+)][0].call(2, 3) }
[method(:puts)][0].call(1, 2)
