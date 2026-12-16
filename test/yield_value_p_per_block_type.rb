# The value of `p yield` / `pp yield` is each call's block value, where the
# calls' blocks answer different types
def t = (p yield)
t { true }
x = t { "s" }
p x
def u = (pp yield)
a = u { 1 }
b = u { 1.5 }
c = u { "s" }
p [a, b, c]
def try
  p yield
rescue => e
  p e.class
end
d = try { 1.5 }
e = try { [1.5] }
f = try { raise "x" }
p [d, e, f]
