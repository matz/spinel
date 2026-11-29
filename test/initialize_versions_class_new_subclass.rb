# A construction of an anonymous subclass (`Class.new(K).new(5)`, held in
# a local or not) reaches the class the builder makes, so it runs the
# version of K's initialize in effect where it runs, as `K.new` does, its
# defaults among them, and a count no version takes raises.
class K
  attr_reader :v
  def initialize(a = 1) = @v = a
end
f = -> { [Class.new(K).new(5).v, Class.new(K).new.v, K.new(3).v] }
g = -> { k = Class.new(K); [k.new.v, k.new(4).v] }
h = -> { (Class.new(K).new(1, 2) rescue $!.message) }
p f.(), g.(), h.()
class K
  def initialize(a = 2) = @v = a * 10
end
p f.(), g.(), h.()
