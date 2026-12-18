# Kernel#Array of a String local that may be nil: nil answers [], a String
# a one-element Array.
v = nil
v = "x" if ARGV.size > 99
p Array(v)
u = "z"
u = nil if ARGV.size > 99
p Array(u)
w = [nil, "x"][0]
p Array(w)
def wrap(a = nil) = Array(a)
p wrap
p wrap("q")
s = "y"
r = Array(s)
r << "more"
p r
