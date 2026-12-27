# A respond_to? the compiler decides, used as a condition, still runs a receiver
# which is a call.
class C; def foo = "foo"; end
def s = (puts "s"; "x")
def i = (puts "i"; 1)
def n = (puts "n"; nil)
def u = (puts "u"; C.new)
def m = (puts "m"; [C.new, 1][ARGV.size])
p(s.respond_to?(:foo) ? s.foo : 0)
p(i.respond_to?(:foo) ? i.foo + 1 : "none")
p(n&.respond_to?(:foo) ? n.foo.upcase : nil)
p(u.respond_to?(:foo) ? u.foo : 0)
p(m.respond_to?(:foo) ? m.foo : 0)
if s.respond_to?(:each) then s.each { |x| p x } else p :no end
if i.respond_to?(:foo)
  p i.foo
elsif u.respond_to?(:foo)
  p u.foo
else
  p :no
end
r = i.respond_to?(:abs) ? i.abs : "s"
p r
def nx = (puts "nx"; nil)
puts(nx&.respond_to?(:x) ? "y" : "n")
if nx&.respond_to?(:x) then puts "y" else puts "n" end
p 1 unless nx.respond_to?(:x)
p(nx&.respond_to?(:x) || 2)
