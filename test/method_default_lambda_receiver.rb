# The Method trampoline knows the receiver through its argument.
# Each lifted lambda must read the class captured by its own function.
class Base
  def self.make(fn = -> { -> { self } })
    fn
  end
  def self.check(fn = -> { name })
    fn.call
  end
end
class Child < Base; end

def invoke(m) = m.call

p invoke(Child.method(:make)).call.call
p Child.method(:check).call
p Base.method(:check).call
