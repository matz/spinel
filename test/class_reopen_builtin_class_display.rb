# Class and Module both reopened: a builtin class prints by Class's to_s and
# inspect, a builtin module by Module's, as their ancestors have it. A
# method only Module defines answers on a module value even where Class is
# reopened with other methods. A singleton method of Class (a `def self.x`
# in a `class Class`, or a module it extends) is Class's own: Class answers
# it, a constant or a value only the run knows, and no other class does.
class Module
  def to_s = "M"
  def inspect = "MI"
  def hello = "hi #{name}"
end
class Class
  def to_s = "C"
  def inspect = "CI"
  def other = 1
end
puts Integer.to_s, Comparable.to_s
puts Integer
puts Comparable
p Integer, Comparable
puts "#{Integer} #{Comparable}"
class Foo; end
module Bar; end
puts Foo, Bar
p Foo, Bar
m = [Comparable, Kernel][ARGV.size]
p m.hello
c = [Integer, String][ARGV.size]
p c.hello, c.other
u = [Bar, Comparable][ARGV.size]
p u.hello

module EM; def em = :em; end
class Class; extend EM; def self.own = :own; end
p Class.em, Class.own
p Integer.respond_to?(:em), Integer.respond_to?(:own)
begin; Integer.em; rescue NoMethodError => e; puts e.message; end
begin; Integer.own; rescue NoMethodError => e; puts e.message; end
cv = [Class, Integer][ARGV.size]
p cv.em, cv.own
i = [Integer, Class][ARGV.size]
begin; i.em; rescue NoMethodError => e; puts e.message; end
