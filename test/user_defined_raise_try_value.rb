# A raise the program defines itself returns, so a begin/rescue or a rescue
# modifier around it answers that value, not the rescue arm's.
module SoftRaise
  def raise(*a) = "module"
end

class OwnClass
  def raise(*a) = "own"
  def try_begin
    x = begin; raise "x"; rescue; 5; end
    x
  end
  def try_mod
    x = (raise "x" rescue 5)
    x
  end
end

class ViaModule
  include SoftRaise
  def try_begin
    x = begin; raise "x"; rescue; 5; end
    x
  end
  def try_mod
    x = (raise "x" rescue 5)
    x
  end
end

class ViaDefineMethod
  define_method(:raise) { |*a| "defined" }
  def try_begin
    x = begin; raise "x"; rescue; 5; end
    x
  end
  def try_mod
    x = (raise "x" rescue 5)
    x
  end
end

class DefinedAfter
  def try_begin
    x = begin; raise "x"; rescue; 5; end
    x
  end
  def try_mod
    x = (raise "x" rescue 5)
    x
  end
  def raise(*a) = "after"
end

# only a singleton raise: the bare call in an instance method is Kernel's
class SingletonOnly
  def self.raise(*a) = "singleton"
  def try_begin
    x = begin; raise "x"; rescue; 5; end
    x
  end
  def try_mod
    x = (raise "x" rescue 5)
    x
  end
end

class RaisesItself
  def raise(*a) = ::Kernel.raise(ArgumentError, "own")
  def try_begin
    x = begin; raise "x"; rescue ArgumentError; 5; end
    x
  end
  def try_mod
    x = (raise "x" rescue 5)
    x
  end
end

class KernelOnly
  def try_begin
    x = begin; raise "x"; rescue; 5; end
    x
  end
  def try_mod
    x = (raise "x" rescue 5)
    x
  end
end

[OwnClass, ViaModule, ViaDefineMethod, DefinedAfter].each do |k|
  o = k.new
  p o.try_begin
  p o.try_mod
end
o = SingletonOnly.new
p o.try_begin
p o.try_mod
o = RaisesItself.new
p o.try_begin
p o.try_mod
o = KernelOnly.new
p o.try_begin
p o.try_mod
