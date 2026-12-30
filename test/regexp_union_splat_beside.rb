# Regexp.union with a splat beside other operands, or whose list the run time makes: one argument that is an Array is
# the list of operands, and each operand is a Regexp or converts to a String.
def e = (p yield) rescue puts("#{$!.class}: #{$!.message}")

f = "x.y"
r = [/y/i, "z"]
e { Regexp.union(f, *r) }

r = ARGV.empty? ? [/a/, /b/] : [/c/]
e { Regexp.union(*r) }
e { Regexp.union(/q/, *r) }
e { Regexp.union(*r, /q/) }

def u4(first, *rest) = Regexp.union(first, *rest)
e { u4("a") }
e { u4("a", /b/) }
e { u4(/a/) }
e { u4("a", "b.c", "d") }

def u5(*a) = Regexp.union(*a)
e { u5 }
e { u5("a", /b/) }
e { u5(["a", "b"]) }
e { u5(["a"], "b") }
e { u5(1) }
e { u5(:s, "t") }

r = []
e { Regexp.union(*r) }
e { Regexp.union("k", *r) }
e { Regexp.union(["k"], *r) }
e { Regexp.union(["k"], *["z"]) }

k = Regexp
r = ["a", "b"]
e { k.union("c", *r) }
e { k.union(*r) }
e { Regexp.union("a", *["b", "c"]) }
e { Regexp.union(*r).match?("xb") }
s = Regexp.union("q", *r)
p s =~ "zzb"

r = ["a", nil]
e { Regexp.union("c", *r) }
e { Regexp.union(*%w[a b], &:x) }
e { Regexp.union(*r.compact) { } }

class C; def to_str = "o.k"; end
def s(x) = (puts "arg #{x}"; x)
r = ["a", C.new, /b/m]
e { Regexp.union(*r) }
e { Regexp.union(r) }
e { Regexp.union([*r, "z"]) }
e { Regexp.union([*["q"]]) }
e { Regexp.union([*[["q"]]]) }
e { Regexp.union(s("a"), *[s("b"), s("c")]) }
e { Regexp.union([1, "a"]) }
e { Regexp.union([:a, "a"]) }
e { Regexp.union([:a]) }
e { Regexp.union("a", *nil) }
e { Regexp.union("a", *"b") }
e { Regexp.union(*(1..2)) }
def a9(*) = Regexp.union(*)
def b9(*r, **k) = Regexp.union(*r, "x")
e { b9("y") }

def a10(*) = Regexp.union(*)
e { a10("k", /j/) }
e { a10(["k", "l"]) }
def b10(*) = Regexp.union("x", *)
e { b10("k") }

ri = [1, 2]
e { Regexp.union(ri) }
rr = [/a/, /b/]
e { Regexp.union(rr) }

class Chg
  def initialize(s) = @s = s
  def to_str = (@s.replace("b"); "c")
end
sm = +"a"
om = [sm, Chg.new(sm)]
e { Regexp.union(om) }
sm = +"a"
e { Regexp.union("k", *[sm, Chg.new(sm)]) }
bn = ["\xC3\xA9".b, /x/]
e { Regexp.union(bn).encoding }
bn.pop
e { Regexp.union(bn).encoding }
e { Regexp.union(*bn).encoding }
e { Regexp.union(*bn, "a").encoding }
class Bin; def to_str = (puts "to_str"; "\xC3\xA9".b); end
def ub(*a) = Regexp.union(*a)
e { ub(Bin.new).encoding }
e { ub(Bin.new, "a").encoding }
e { Regexp.union(:"a.b") }
