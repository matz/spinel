# A method of Object or Numeric bound to a value of a builtin class runs with
# that value as self, whether the value's type is known or it is read from an
# Array.
class Object
  def zz(*a, k: 0) = [self, a, k]
  def text = "<#{self}>"
  def with(&b) = b.call(self)
end
class Numeric
  def twice = self + self
end

big = 10**30
um = Object.instance_method(:zz)
p um.bind(big).call(1, k: 2)
p Object.instance_method(:zz).bind(3r).call, Object.instance_method(:zz).bind(2i).call
p Object.instance_method(:zz).bind(1..3).call(4), Object.instance_method(:zz).bind(1.5).call
p Object.instance_method(:zz).bind(/x/).call, Object.instance_method(:zz).bind(String).call
p Object.instance_method(:text).bind(Time.at(0).utc).call
p Object.instance_method(:text).bind("ab".match(/b/)).call
p Object.instance_method(:text).bind("a".."c").call
p Object.instance_method(:text).bind($stdout).call == "<#{$stdout}>"
p Object.instance_method(:text).bind_call(big), Object.instance_method(:text).bind_call(3r)
p Object.instance_method(:with).bind(big).call { |x| x + 1 }

[10**30, 3r, 1..2, 2.5, 7, nil].each do |v|
  p Object.instance_method(:zz).bind(v).call, Object.instance_method(:text).bind_call(v)
end

p Numeric.instance_method(:twice).bind(big).call, Numeric.instance_method(:twice).bind(2.5).call

m = Object.instance_method(:zz).bind(10**40)
500.times { |i| ["a" * 100, i.to_s] }
GC.start
p m.call, m.receiver, m.owner, m.unbind.bind(5r).call
p [1, 2].map(&m)

# One receiver bound by its type and out of an Array gives equal Methods.
class Object
  def value = self
end
same = Object.instance_method(:value)
[Time.at(0), $stdout, "ab".match(/a/), [1, 2].each, proc { 1 }, RuntimeError.new("x"), Random.new(1)].each_with_index do |v, i|
  p [i, same.bind(v) == same.bind(v)]
end
t = Time.at(0)
v = [t, 0][ARGV.length]
p same.bind(t) == same.bind(v), same.bind(v) == same.bind(t), same.bind(t).eql?(same.bind(v)), same.bind(t).hash == same.bind(v).hash
p({ same.bind(t) => 1 }[same.bind(v)], same.bind(t) == same.bind(Time.at(0)), same.bind(t) == same.bind([Time.at(1), 0][ARGV.length]))
o = $stdout
p same.bind(o) == same.bind([o, 0][ARGV.length]), same.bind(o) == same.bind([$stderr, 0][ARGV.length])
b = 10**30
p same.bind(b) == same.bind([b, 0][ARGV.length]), same.bind(b) == same.bind([b + 1, 0][ARGV.length])
n = ARGV.empty? ? 5 : nil
p same.bind(n) == same.bind([5, "s"][ARGV.length]), same.bind(n) == same.bind(6), same.bind(0) == same.bind([nil, 0][ARGV.length])
k = String
p same.bind(k) == same.bind([k, 0][ARGV.length]), { same.bind(k) => 1 }[same.bind([k, 0][ARGV.length])], same.bind(k) == same.bind(Array)
