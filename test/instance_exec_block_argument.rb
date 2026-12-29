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

# a method the program gives the receiver under a name the compiler uses for a function of its own
class Integer
  def __env_to_h = :receiver
end
p 1.instance_exec { __env_to_h }
p 1.instance_eval { __env_to_h }
class Named
  def __blk_conv(x) = [:mine, x]
end
class Twice
  def to_proc = proc { |x| x * 2 }
end
p Named.new.instance_exec([Twice.new, :to_s][ARGV.size]) { |blk| [1, 2].map(&blk) + [__blk_conv(1)] }
