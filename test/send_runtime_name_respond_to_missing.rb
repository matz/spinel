# respond_to? reached through a send of a name read at run time asks the
# program's respond_to_missing?, with include_all, as the written call does.
class Hook
  def self.respond_to_missing?(name, all) = name == :dyn || (all && name == :closed)
end
class Obj
  def respond_to_missing?(name, all) = name == :ghost || (all && name == :hidden)
end
i = ARGV.size
n = [:respond_to?, :itself][i]
p Hook.respond_to?(:closed, true), Hook.__send__(n, :closed, true)
p Hook.send(n, :closed), Hook.public_send(n, :dyn), Hook.send(n, :other, true)
o = Obj.new
p o.send(n, :ghost), o.__send__(n, :hidden), o.__send__(n, :hidden, true), o.send(n, :to_s)
b = [o, 1][i]
p b.send(n, :ghost), b.send(n, :hidden, true), b.send(n, :nope)
