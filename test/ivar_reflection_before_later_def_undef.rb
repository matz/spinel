# The builtin ivar readers answer before a later def and undef of their name
class C; def initialize; @a = 1; end; end
p C.new.instance_variables
p C.new.instance_variable_get(:@a)
p C.new.instance_variable_defined?(:@a)
def m1 = C.new.instance_variables
p m1
class C
  def instance_variables = [:x]
  def instance_variable_get(n) = 9
  def instance_variable_defined?(n) = :own
  p C.new.instance_variables, C.new.instance_variable_get(:@a), C.new.instance_variable_defined?(:@a)
  undef instance_variables
  undef_method :instance_variable_get
  remove_method :instance_variable_defined?
end
p C.new.instance_variable_defined?(:@a)
begin; C.new.instance_variables; rescue NoMethodError => e; p e.message; end
begin; C.new.instance_variable_get(:@a); rescue NoMethodError => e; p e.message; end
begin; m1; rescue NoMethodError => e; p e.message; end
class D; def initialize; @b = 2; end; end
class E < D; end
p E.new.instance_variables
class D; def instance_variables = []; end
class E; undef instance_variables; end
p D.new.instance_variables
begin; E.new.instance_variables; rescue NoMethodError => e; p e.message; end
class N1; end
p N1.new.nil?
class N1; def nil? = :own; undef nil?; end
begin; N1.new.nil?; rescue NoMethodError => e; p e.message; end
