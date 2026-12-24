# A builtin class's own method comes ahead of BasicObject's, a private one on BasicObject stays closed where one builtin
# class has a public one, and a class with a method_missing reaches BasicObject's in an instance_eval block.
class BasicObject
  def size = 7
  alias zal size
  def next = :next
  def desc = 5
  private def zz = 7
end
class Sized
  def size = [:k, super]
end
class Integer
  def zz = :int
end
class Hook
  def method_missing(name, *) = [:missing, name]
end

# (Integer#size is the word's bytes: 8, or 4 on a 32-bit build)
p [5, "s", Sized.new].map { |x| x.size }.then { |a| [a[0] == 1.size, *a.drop(1)] }
p [1].each.size, [1].each.next, [1].each.send(:size)

def try
  p yield
rescue NoMethodError => e
  puts e.message
end
try { 5.zz }
try { "s".zz }
try { [1].zz }
try { nil.zz }
try { true.zz }
[1, "s", [1], nil, 1.5].each { |x| try { x.zz } }

p Hook.new.instance_eval { desc }
p Hook.new.instance_eval { desc + 1 }
p Hook.new.instance_exec(2) { |n| desc * n }
p Hook.new.instance_eval { other }
