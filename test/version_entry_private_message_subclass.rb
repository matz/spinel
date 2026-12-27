# The message of a method_missing's super names the method the receiver's own class finds: a subclass that undefines or
# defines again a conditional private name of its superclass has an answer of its own.
class P
  def method_missing(name, *args) = super
  if ARGV.empty?
    private def pw = 1
    private def two = 2
  end
  if ARGV.size > 3
    private def off = 3
  end
end
class C < P
  undef_method :pw
end
class D < C; end
class E < D
  if ARGV.empty?
    private def pw = 3
  end
end
class F < P
  protected def pw = 4
end
class I < P
  undef_method :two if ARGV.size > 3
end
module U
  def pw = :u
  undef_method :pw
end
class G < P
  include U
end

def tell(o)
  puts((o.pw rescue $!.message))
  puts((o.two rescue $!.message))
  puts((o.off rescue $!.message))
  puts((o.zip rescue $!.message))
end
[P.new, C.new, D.new, E.new, F.new, G.new, I.new].each { |o| tell(o) }
puts((P.new.pw rescue $!.message))
puts((D.new.pw rescue $!.message))
puts((E.new.pw rescue $!.message))
puts((F.new.pw rescue $!.message))

# ...and a name that a module Object includes, or a reopened Object, holds is every object's
module M
  if ARGV.empty?
    private def from_mod = 1
  end
  if ARGV.size > 3
    private def not_made = 1
  end
end
class Object
  include M
  if ARGV.empty?
    private def from_object = 2
  end
end
class K
  def method_missing(name, *args) = super
end
puts((K.new.from_mod rescue $!.message))
puts((K.new.not_made rescue $!.message))
puts((K.new.from_object rescue $!.message))
puts((P.new.from_object rescue $!.message))
