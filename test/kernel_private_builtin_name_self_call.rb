# A program's private Kernel or Object method with a builtin's name (puts,
# print, p) answers a bare call and `self.` on main, as CRuby's lookup finds
# it ahead of the builtin; an explicit other receiver and public_send still
# raise for its visibility.
module Kernel
  public def puts(*a) = $stdout.write("mine ", a.join(","), "\n")
  def print(*a) = $stdout.write("P[", a.join, "]\n")
end
module Kernel
  private :puts
  private :print
end
puts "a"
x = puts("b", "c")
$stdout.write(x.inspect, "\n")
self.puts "d"
send(:puts, "e")
print "x", "y"
self.print "z"
puts("f"); puts("g")
begin
  Object.new.puts "h"
rescue NoMethodError => e
  $stdout.write(e.class.name, "\n")
end
begin
  public_send(:puts, "i")
rescue NoMethodError => e
  $stdout.write(e.class.name, "\n")
end
r = (puts("r") rescue :resc)
$stdout.write(r.inspect, "\n")

class Object
  private def p(*a) = $stdout.write("p[", a.map(&:inspect).join(","), "]\n")
end
p 3
v = p(nil)
$stdout.write(v.inspect, "\n")
class Object
  private def tap = :ptap
end
p [1, "s"].map { |o| o.send(:tap) }
h = {a: 1}
p h.send(:tap)
[nil, [2]].each { |o| p o.send(:tap) }
