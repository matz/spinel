# The program defines Array#freeze again, and `RESERVED.freeze` runs as a
# statement before the macro: the call's name says nothing of what it does,
# so the constant stays a name and the program is refused.
class Array
  def freeze
    self << :blocked
    self
  end
end
RESERVED = [:safe]
RESERVED.freeze
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n)
  end
  f :safe
  f :blocked
  f :ok
end
p C.instance_methods(false).sort
