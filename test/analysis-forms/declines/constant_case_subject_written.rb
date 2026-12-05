# The subject of a case is handed to `===`, which the program defines: the
# object `each` answers is written there before the macro runs, so the
# constant stays a name and the program is refused.
class Blocker
  def self.===(subject)
    subject << :blocked
    true
  end
end
RESERVED = [:safe]
case RESERVED.each { |x| }
when Blocker then nil
end
class C
  def self.f(n)
    attr_accessor(n) unless RESERVED.include?(n)
  end
  f :safe
  f :blocked
  f :ok
end
p C.instance_methods(false).sort
