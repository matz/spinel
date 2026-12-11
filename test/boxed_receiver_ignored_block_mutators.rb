# A block given to a builtin that runs none, on a receiver read out of a
# mixed Array (so boxed): the call answers as it would without the block, as
# on a typed receiver and in CRuby. pop, shift, rotate!, delete_at and the
# others raised NoMethodError, and a `break` in such a block failed the C
# build ("'break' statement not in loop or switch statement").
def arr = [[[3, 4], 1, [3, 4], 2], :x][ARGV.size]
def one = [[7], :x][ARGV.size]
def hsh = [{ a: 1, b: nil }, :x][ARGV.size]
def str = [+"abc", :x][ARGV.size]

a = arr
p a.pop { raise "never" }
p a.shift { break :cut }
p a
a = arr
p a.rotate! { }
p a.reverse! { }
p a.delete_at(1) { }
p a.slice!(0) { }
p a.compact! { }
p a.flatten! { }
p a.clear { }
b = proc { raise "never" }
a = arr
p a.pop(&b)
p a.shift(&nil)
p a.rotate!(&b)
p arr.assoc(3) { }
p arr.rassoc(4) { }
p arr.deconstruct { }
p arr.to_ary { }
p one.sample { }
p one.shuffle! { }

h = hsh
p h.shift { }
p h.compact! { }
p h.assoc(:a) { }
p h.clear { }
s = str
p s.reverse! { }
p s.slice!(0) { }
p s.clear { }
