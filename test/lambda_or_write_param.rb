# A lambda stored with `||=` or `&&=` into an element, an attribute, a class
# variable, a global or a constant is called with the argument it is given;
# its parameter was typed as an Integer where only `=` stored it.
class Holder
  attr_accessor :fn
  @@shared = nil
  def self.shared
    @@shared ||= ->(s) { s.upcase }
    @@shared.call("class")
  end
end

cache = {}
cache[:k] ||= ->(s) { s.upcase }
p cache[:k].call("index")

list = [nil, nil]
list[1] ||= ->(s) { s + "!" }
p list[1].call("array")

held = { j: 1 }
held[:j] &&= ->(s) { s.reverse }
p held[:j].call("and")

h = Holder.new
h.fn ||= ->(s) { s * 2 }
p h.fn.call("attr")

$gl ||= ->(s) { s.capitalize }
p $gl.call("global")

CONST_FN ||= ->(s) { s.length }
p CONST_FN.call("constant")

p Holder.shared
