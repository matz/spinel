# concat of a splat (`o.concat(*lists)`) into an Array of Integer that only the run tells from a String: the Array
# is built to hold what the Arrays of the splat bring, as it is for concat(list).
def c1(o, a) = o.concat(a)
def c2(o, *a) = o.concat(*a)
def c3(o, *a, &b) = o.concat(*a, &b)
def c4(o, *a, &b) = o.push(*a, &b)
def c5(o, *a, &b) = o.replace(*a, &b)
k = ARGV.size
def t = yield
def try(n)
  p [n, yield]
rescue => e
  p [n, e.class, e.message]
end
try(1) { c1([[1, 2], +"abc"][k], ["x"]) }
try(2) { c2([[1, 2], +"abc"][k], ["x"]) }
try(3) { c3([[1, 2], +"abc"][k], ["x"]) }
try(4) { c4([[1, 2], +"abc"][k], "x") }
try(5) { c5([[1, 2], +"abc"][k], ["x"]) }
try(6) { c2([[1, 2], +"abc"][k], ["x"], [:y]) }
try(7) { c2([[1, 2], +"abc"][k]) }
def d1(o, a) = o.concat(a)
try(8) { d1([[1, 2], +"abc"][k], ["x"]) }
try(9) { d1([[1, 2], +"abc"][k], [:z]) }
try(10) { a = [1]; xs = [["x"], [2.5]]; a.concat(*xs) }
try(11) { a = [1]; xs = [[3], [4]]; a.concat(*xs) }
try(12) { a = [1]; a.concat(*[["q"]], [2]) }
try(13) { a = [1.5]; b = a; b.concat(*[[:s]]); a }
try(14) { a = [1]; xs = [["x"]]; a.push(*xs) }
try(15) { h = { k: [1] }; h[:k].concat(*[["s"]]); h }
S = Struct.new(:v)
try(16) { s = S.new([1]); s.v.concat(*[["s"], [nil]]); s.v }
try(17) { a = [1]; a.concat(*[]) }
try(18) { a = [1]; a.concat(*nil) }
try(19) { a = [1]; a.concat(*[[1], 2]) }
try(20) { s = +"a"; s.concat(*["b", 99]) }
try(21) { [[1, 2], +"abc"][k + 1].concat(*["d", "e"]) }
