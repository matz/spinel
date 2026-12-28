# A block argument that is no Proc yet, in a block run on another self: the
# conversion is the compiler's own call, no method of that self.
class ToProcObject
  def to_proc = proc { |x| [:object, x] }
end

class Yielder
  def one = yield(1)
end

[:to_s, ToProcObject.new].each { |t| p(Object.new.instance_exec { Yielder.new.one(&t) }) }
o = Object.new
o.instance_exec { p [:to_s, ToProcObject.new].map { |t| Yielder.new.one(&t) } }

class Missing
  def initialize(t) = @t = t
  def method_missing(n, *a, &b) = @t&.public_send(n, *a, &b)
end
n = %i[one][ARGV.size]
[:to_s].each { |t| p(Object.new.instance_exec { Missing.new(nil).send(n, &t) }) }
