# A call, a respond_to? or a method list that runs before a later attr_*
# or alias_method has made the method finds none, as CRuby's does.
class K
  def a = 1
  p instance_methods(false).sort
  attr_reader :late_in_body
  p instance_methods(false).sort
end

o = K.new
begin; p o.r; rescue NoMethodError => e; p e.message; end
begin; o.w = 3; rescue NoMethodError => e; p e.message; end
begin; p o.a2; rescue NoMethodError => e; p e.message; end
p o.respond_to?(:r), K.method_defined?(:r), K.public_method_defined?(:x=)
p K.method_defined?(:a2), o.respond_to?(:a2)
p K.instance_methods(false).sort

class K
  attr_reader :r
  attr_writer :w
  attr_accessor :x
  alias_method :a2, :a
  def initialize; @r = 5; end
end

o.w = 3
o.x = 4
p o.r, o.x, o.a2, o.instance_variable_get(:@w)
p K.new.r
p o.respond_to?(:r), K.method_defined?(:r), K.public_method_defined?(:x=)
p K.instance_methods(false).sort

class P; def a = 1; end
class Q < P; end
q = Q.new
begin; p q.r; rescue NoMethodError => e; p e.message; end
begin; p q.a2; rescue NoMethodError => e; p e.message; end
class P; attr_reader :r; alias_method :a2, :a; end
p q.r, q.a2
