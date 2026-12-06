# p runs a program's own Hash#inspect, also for a Hash held in an Array, a
# Hash, a Struct or an object, or boxed. to_s, interpolation and pp keep
# the builtin text, as in CRuby.
class Hash
  def inspect
    "H(#{size})"
  end
end
p [1.5], { c: 3 }
p({ a: 1 })
h = { "k" => "v" }
p h
puts h.inspect
p({})
p [{ a: 1 }, 2]
p({ a: { b: 1 } })
x = [{ a: 1 }, 3][ARGV.size]
p x
S = Struct.new(:h)
p S.new({ 1 => 2 })
class Holder
  def initialize
    @h = { z: 1 }
  end
end
puts Holder.new.inspect.sub(/0x\h+/, "XX")
puts "#{h}"
puts h.to_s
e = {}
e[1] = 2
p e
pp h
def show(v) = p(v)
show({ q: 1 })
show(1)
t = Hash.new(0)
p t
