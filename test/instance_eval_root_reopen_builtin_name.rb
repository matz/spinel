# A Kernel or Object reopening of a builtin name (puts, print, center) is the
# method a boxed self or receiver reaches, unless its own class answers the
# name ahead of Object (IO's puts, String's center).
module Kernel
  def puts(*a) = $stdout.write("mine ", a.join(","), "\n")
end
module Kernel; private :puts; end

nil.instance_eval { puts "on nil" }
v = nil.instance_eval { puts "tail" }
$stdout.write(v.inspect, "\n")

class Foo; end
Foo.new.instance_eval { puts "on foo" }
Foo.new.instance_exec(3) { |n| puts "foo #{n}" }

class Bar
  def puts(*a) = $stdout.write("bar's ", a.join(","), "\n")
end
Bar.new.instance_eval { puts "own" }

[nil, 5, "s", Object.new, $stdout].each { |o| o.instance_eval { puts "each" } }

class Object
  def print(*a) = $stdout.write("pr ", a.join(","), "\n")
  def center(n) = :obj
end
r = [nil, 5, Object.new].map { |o| o.print("v") }
$stdout.write(r.inspect, "\n")
[nil, "ab", 5, Object.new].each { |o| $stdout.write(o.center(4).inspect, "\n") }

# An included Enumerable answers min ahead of Object's: a Bag reaches it.
class Bag; include Enumerable; def each; yield 3; yield 1; end; end
class Object; def min(*a) = :objmin; end
[Bag.new, nil, 7].each { |o| $stdout.write(o.min(1).inspect, "\n") }
