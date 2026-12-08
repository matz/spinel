# `*=`, `%=` and `<<=` on a String local: `s = s <op> x`, the binary
# operator's answer stored back (each was refused at compile time).
s = "ab"
s *= 3
p s
n = 2
t = "-"
t *= n
p t
f = "%d-%s"
f %= [1, "x"]
p f
g = "%05.1f"
g %= 2.5
p g
h = "%s|"
h %= "q"
p h
k = "%s"
k %= nil
p k

# the value of the assignment is the new String
u = "xy"
v = (u *= 2)
p v, u

# another name keeps the old String
a = "z"
b = a
a *= 2
p a, b

# the local is read before the operand runs
w = "w"
w *= (w = "q"; 2)
p w

# a parameter, and a local a block captures
def rep(fmt, r)
  fmt *= r
  fmt
end
p rep("ab", 2), rep("c", 0)
cap = "c"
[1, 2].each { |i| cap *= 2 }
p cap
fmt = "%d"
[3].each { |i| fmt %= i }
p fmt

# `<<=` appends in place and assigns the same String
m = +"m"
other = m
m <<= "n"
p m, other, m.equal?(other)

# a negative count is String#*'s ArgumentError
e = "e"
begin
  e *= -1
rescue ArgumentError => ex
  p ex.message
end
p e
