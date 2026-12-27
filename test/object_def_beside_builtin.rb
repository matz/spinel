# The same with the method on Object: a private one stays closed on the builtin classes that have none of the name.
class Object
  def desc = 5
  private def zz = 7
end
class Integer
  def zz = :int
end
class Hook
  def method_missing(name, *) = [:missing, name]
end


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
