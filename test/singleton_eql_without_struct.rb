# A program with no Struct or Hash-key class: a plain class's own eql? still
# decides Array#eql? and uniq, also when one operand has a singleton method
# and is of a synthesized subclass the program sees as its class.
class K
  attr_reader :v
  def initialize(v); @v = v; end
  def eql?(o); o.is_a?(K) && v == o.v; end
end
a = K.new(1); b = K.new(1)
def a.extra; :extra; end
p a.eql?(b), [a, nil].eql?([b, nil]), b.eql?(a), [b].eql?([a])
c = K.new(2); d = K.new(2)
p c.eql?(d), [c].eql?([d]), [c].eql?([K.new(3)])
p [a, b].uniq.size, [c, d].uniq.size
