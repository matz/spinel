# `lazy` answers an enumerator over the object itself, whose `each` answers
# the object: the write through it changes the constant before the macro
# runs, so the constant stays a name and the program is refused.
RESERVED = [:safe]
RESERVED.lazy.each { |x| } << :blocked
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n)
  end
  f :safe
  f :blocked
  f :ok
end
p C.instance_methods(false).sort
