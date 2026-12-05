# The constant's value is a core method's answer on another constant, and
# the program redefines that method: what the evaluator would compute is not
# what runs, so the constant stays a name and the program is refused.
class Hash
  def keys = [:other]
end
TABLE = { tag: 1 }
RESERVED = TABLE.keys
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n)
  end
  f :tag
  f :other
end
p C.instance_methods(false).sort
