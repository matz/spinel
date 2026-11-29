# A bare raise or abort the program defines itself returns: it ends no path.
# The trailing call of a method with an explicit return, and the guard
# `abort "x" unless v.is_a?(String)`, do not end the method or narrow v.
def abort(msg) = "aborted #{msg}"

def guard(v)
  unless v.is_a?(String)
    abort "not a String"
  end
  v
end

class OwnRaise
  def raise(*a) = :soft
  def calc(n)
    return n + 1 if n > 0
    raise ArgumentError
  end
end

module SoftRaise
  def raise(*a) = :module_soft
end

class ViaModule
  include SoftRaise
  def calc(n)
    return n * 2 if n > 0
    raise ArgumentError
  end
end

class ViaDefineMethod
  define_method(:raise) { |*a| :defined_soft }
  def calc(n)
    return n - 1 if n > 0
    raise ArgumentError
  end
end

class DefinedAfter
  def calc(n)
    return n + 10 if n > 0
    raise ArgumentError
  end
  def raise(*a) = :after_soft
end

# a Kernel raise still ends the method, and a program's own raise that
# raises ends it too
class KernelRaise
  def calc(n)
    return n + 1 if n > 0
    raise ArgumentError
  end
end

class RaisesItself
  def raise(*a) = ::Kernel.raise(RuntimeError, "own")
  def calc(n)
    return n + 1 if n > 0
    raise ArgumentError
  end
end

p guard("s")
p guard(3)

p OwnRaise.new.calc(1)
p OwnRaise.new.calc(-1)
p ViaModule.new.calc(2)
p ViaModule.new.calc(-1)
p ViaDefineMethod.new.calc(2)
p ViaDefineMethod.new.calc(-1)
p DefinedAfter.new.calc(1)
p DefinedAfter.new.calc(-1)
p KernelRaise.new.calc(1)
begin
  KernelRaise.new.calc(-1)
rescue ArgumentError => e
  p e.class
end
p RaisesItself.new.calc(1)
begin
  RaisesItself.new.calc(-1)
rescue RuntimeError => e
  p e.message
end
