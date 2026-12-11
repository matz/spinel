# --emit-types names the owner of a record that shares its place with
# another one. A module's method is analyzed for the module and for each
# class that includes it, a class method that calls `new` for each
# subclass it is called on, and each analysis has a record at the same
# span. The emit-types leg of infer-test reads this.
module Step
  def bump(by)
    @n = @n + by
  end
end

class Ticks
  include Step
  def initialize; @n = 0; end
end

class Meter
  include Step
  def initialize; @n = 0.0; end
end

class Base
  def self.make(x)
    y = x
    new
  end
end
class A < Base; end
class B < Base; end

p Ticks.new.bump(1)
p Meter.new.bump(0.5)
p A.make(1).class
p B.make("s").class
