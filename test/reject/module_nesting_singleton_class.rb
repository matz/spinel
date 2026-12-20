# spinel: reject-unsupported: Module.nesting inside `class << x`
# CRuby's nesting there starts with the singleton class (#<Class:A>), which is not modeled.
class A
  class << self
    p Module.nesting
  end
end
