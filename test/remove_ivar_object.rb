# remove_instance_variable on a value-type object, a heap-held class's
# object and a bare Object: the removed value, then the name is gone.

def t
  yield
rescue => e
  [e.class, e.message.sub(/: #<.*/, "")]
end

class V
  def initialize = (@x = 2)
end
v = V.new
p v.remove_instance_variable(:@x), v.instance_variable_defined?(:@x)
p t { v.remove_instance_variable(:@x) }
p t { v.remove_instance_variable(:@zz) }

class H
  attr_accessor :a
  def initialize = (@a = 1; @b = "s")
  def b = @b
end
h = H.new
h.a = 7
p h.remove_instance_variable("@a"), h.instance_variables, h.b
p h.remove_instance_variable(:@b), h.b, h.instance_variables
h.a = 9
p h.instance_variable_defined?(:@a), h.a
h.freeze
p t { h.remove_instance_variable(:@a) }

o = Object.new
o.instance_variable_set(:@a, 1)
o.instance_variable_set(:@b, 2)
p o.remove_instance_variable(:@a), o.instance_variables
p t { o.remove_instance_variable(:@a) }
p t { o.remove_instance_variable(:@zz) }
p t { o.remove_instance_variable("zz") }
o.freeze
p t { o.remove_instance_variable(:@b) }
p o.instance_variables

class VI
  def initialize(flag)
    @x = "s" if flag
    p self.instance_variable_defined?(:@x)
  end
end
VI.new(true)
VI.new(false)

oz = Object.new
begin
  oz.remove_instance_variable(:@zz)
rescue NameError => e
  p e.receiver.equal?(oz), e.name
end

ol = Object.new
begin
  ol.remove_instance_variable(:@aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa)
rescue NameError => e
  p e.name.size, e.name == :@aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, e.receiver.equal?(ol)
end
