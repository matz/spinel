# `TABLE.freeze` as a statement of the macro's body is the run time's: it
# stays in the expansion, so the constant is frozen after the call as in CRuby.
TABLE = []
class C
  def self.f(n)
    TABLE.freeze
    attr_accessor n
  end
  f :a
end
p C.instance_methods(false), TABLE.frozen?
