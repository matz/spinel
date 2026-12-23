# A program's Proc#inspect with no to_s of its own: an interpolation, to_s,
# join and %s keep the builtin's to_s.
class Proc
  def inspect = "PI"
end

def given(&b) = "<#{b}>"[0, 8]
def absent(&b) = "<#{b}>"
def shown(&b) = [b.to_s[0, 7], b.inspect, format("%p", b), format("%s", b)[0, 7]]

p given { 1 }, absent, shown { 1 }
x = proc { 2 }
puts "#{x}"[0, 7], "a#{x}b"[0, 8], x.to_s[0, 7], x.inspect
p x, [x], { a: x }
puts [x, 1].join("-")[0, 7], format("%s", x)[0, 7], format("%p", x)
[x, 3].each { |v| puts "#{v}"[0, 7] }
add = ->(a, b) { a + b }.curry
puts "#{add}"[0, 7]
