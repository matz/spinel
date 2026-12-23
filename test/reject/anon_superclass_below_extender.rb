# A class below an anonymous one inherits the module's method from the class which extends the module. (CRuby prints
# the anonymous class.)
module CM
  def up = superclass
end
class Base; extend CM; end
class A < Class.new(Base); end
p A.up
