# inspect or to_s of a yield in a block that yields again, whose callers
# yield an Integer at one site and a String (or another builtin) at another
def t = puts(yield.inspect)
def tt
  t { yield }
end
tt { 1 }
tt { "x" }
def u = puts(yield.to_s)
def uu
  u { yield }
end
uu { 2 }
uu { "y" }
uu { :z }
uu { nil }
def v
  s = yield.inspect
  puts s
end
def vv
  v { yield }
end
vv { 3.5 }
vv { "w" }
vv { [1, "a"] }
vv { {k: 1} }
