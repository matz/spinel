# `each` on the constant with its value dropped: the last statement of a
# class body, of a begin block and of an if branch that stand as statements
# of the program. The guard's constant is still decided.
RESERVED = [:safe]
class Before
  RESERVED.each { |x| x }
end
begin
  RESERVED.each { |x| x }
end
if RESERVED.size == 1
  RESERVED.each { |x| x }
end
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n)
  end
  f :safe
  f :ok
end
p C.instance_methods(false).sort
