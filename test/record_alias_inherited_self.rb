Base = Struct.new(:x)
class << Base; alias saved []; end
def Base.wrap = saved(3)
Parent = Base
class Child < Parent; end
p Child.wrap.class   # CRuby prints Child
