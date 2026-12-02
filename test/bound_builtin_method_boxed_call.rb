# A bound builtin's Method called boxed -- out of an Array or a Hash, or
# from a local that may also hold nil -- answers as a direct call does,
# for a builtin whose read may answer nil (Array#[], Array#at, String#index,
# Hash#[]) and for one whose argument is not an Integer (a Hash key, a
# String operand).

a = [10, 20]
m = a.method(:[])
m = nil if ARGV.size > 99
p m.call(0)
p m.call(5)

p [a.method(:[])][0].call(0)
p({ m: a.method(:[]) }[:m].call(1))
p [[1.5, 2.5].method(:[])][0].call(1)
p [a.method(:at)][0].call(1)
p [{ "a" => 1 }.method(:[])][0].call("a")
p [{ "a" => 1 }.method(:[])][0].call("zz")
p ["abc".method(:+)][0].call("d")

s = "abc".method(:index)
s = nil if ARGV.size > 99
p s.call("c")
p s.call("z")

f = { a: 1 }.method(:fetch)
f = nil if ARGV.size > 99
p f.call(:a)

g = a.method(:at)
g = nil if ARGV.size > 99
p g.call(1)
p g[0]
p g.(1)
p g.to_proc.call(1)
p g.call(-3)
