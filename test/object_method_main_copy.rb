# A top-level def that uses an ivar and runs on main and on other objects: main's calls run a copy of its own
def bump
  @n += 1
end
def add(k = 1, *r, z: 0, &b)
  @n += k + r.sum + z
  b ? b.call(@n) : @n
end
def fact(n)
  @depth = n
  n < 2 ? 1 : n * fact(n - 1)
end
def boom
  @seen = true
  raise "boom"
end
def twice = bump + bump
def lst = @lst ||= []
def pair
  @a, @b = 1, "x"
  [@a, @b]
end
@n = 0
class K
  def initialize = @n = 100
  def go = bump
  def ad = add(2, 3, z: 4) { |x| x * 2 }
  def fa = fact(4)
  def bo = boom
  def tw = twice
  def ls = lst << 1
  def pa = pair
  def st = instance_variables.sort
end
k = K.new
p bump, k.go, @n
p add, add(2), add(1, 2, z: 3), add { |x| x + 1 }, k.ad, @n
p fact(5), k.fa, @depth
begin
  boom
rescue => e
  p e.message, e.backtrace_locations&.first&.label, e.backtrace.first[/in .*/]
end
begin
  k.bo
rescue => e
  p e.message, e.backtrace.first[/in .*/]
end
p twice, k.tw, @n
lst << 5
p lst, k.ls, @lst
p pair, k.pa, k.st
3.times { bump }
[1].each { |x| add(x) }
p @n
o = Object.new
o.instance_eval { @n = 7; p bump }
p @n
p defined?(bump), respond_to?(:bump, true), Object.private_instance_methods(false).grep(/bump|main/)
p send(:bump), method(:bump).call, method(:bump).name, @n
def self.mine = bump
p mine
begin
  add(1, y: 2)
rescue ArgumentError => e
  p e.message
end
begin
  bump(1)
rescue ArgumentError => e
  p e.message
end
def hop = @m = (@m || 0) + 1
class K2
  def go = hop
  def run(&b) = instance_eval(&b)
end
k2 = K2.new
k2.go
k2.run { hop; hop }
p @m, k2.go
hop
p @m
def hop = @m = (@m || 0) + 10
hop
p @m, k2.go
