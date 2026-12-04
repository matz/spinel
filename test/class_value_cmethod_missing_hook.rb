# A call on a Class value that no class answers reaches the class-side
# method_missing of the class the value holds at run time, as CRuby's does;
# a class without one raises NoMethodError naming the method.
class Hooked
  def self.method_missing(name, *args, &blk)
    [:hooked, name, args, blk ? blk.call : nil]
  end
end
class Sub < Hooked
end
class Bare
  def self.hi = :hi
end
module Mod
  def self.method_missing(name, *args) = "mod:#{name}:#{args.size}"
end
def cls(v) = v
def arg(x)
  puts "arg #{x}"
  x
end
p cls(Hooked).zork(arg(1), arg(2))
p cls(Sub).zork { :blk }
p cls(Bare).hi
k = ARGV.empty? ? Hooked : Bare
p k.zork(3)
begin
  cls(Bare).zork(arg(4))
rescue NoMethodError => e
  p e.message
end
def mod(m) = m
p mod(Mod).anything(1, 2)
