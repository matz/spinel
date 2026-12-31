# spinel: share
# e.method(:name) in a rescue clause that names a superclass of e's class, and
# method(:name) on self in a method the superclass defines, bind the method e's
# own class has. Until a subclass has defined the name, the capture on self
# raises NameError.
class Failure < StandardError
  def zap(v) = [:failure, v]
  def own = method(:zap)
end
class Redefined < Failure
  def zap(v) = [:redefined, v]
end
class Hidden < Failure
  private def zap(v) = [:hidden, v]
end
class Aliased < Failure
  def other(v) = [:other, v]
  alias zap other
end
class Defined < Failure
  define_method(:zap) { |v| [:defined, v] }
end
class Extending < Redefined
  def zap(v) = [super, :extending]
end
class Inheriting < Redefined; end
class Shown < Hidden
  public :zap
end
class Wider < Hidden
  def zap(v, *more) = [:wider, v, more]
end

def rescued(k)
  raise k, "m"
rescue Failure => e
  m = e.method(:zap)
  puts "#{k}: #{m.call(1).inspect} #{m.name} #{m.arity} #{m.receiver.equal?(e)}"
  puts "  unbound #{m.unbind.bind(e).call(2).inspect} #{e.method(:zap).unbind.bind(e).call(3).inspect}"
  puts "  as a proc #{m.to_proc.call(4).inspect}, as a block #{[5, 6].map(&m).inspect}"
  puts "  through self #{e.own.call(7).inspect}"
end
[Failure, Redefined, Hidden, Aliased, Defined, Extending, Inheriting, Shown, Wider].each { |k| rescued(k) }

# a method only the subclasses have, some of them later
class Fault < StandardError
  def code_now = method(:code).call
end
class Early < Fault
  def code = :early
end
class Late < Fault; end
class Never < Fault
  def install
    def code = :never
  end
end

def told(e)
  puts "#{e.class}: #{e.code_now}"
rescue NameError => n
  puts "#{e.class}: #{n.class}: #{n.message}"
end
[Early, Late, Never, Fault].each { |k| told(k.new) }
begin
  Late.new.code_now
rescue NameError => n
  p n.name
end
class Late
  def code = :late
end
told(Early.new)
