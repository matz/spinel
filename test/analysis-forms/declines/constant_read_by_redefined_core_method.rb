# The program defines Array#size again, and a call of it on the constant
# runs before the macro: the call's name says nothing of what it does, so
# the constant stays a name and the program is refused.
class Array
  def size
    self << :blocked
    1
  end
end
RESERVED = [:safe]
RESERVED.size
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n)
  end
  f :safe
  f :blocked
  f :ok
end
p C.instance_methods(false).sort
