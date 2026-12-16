# A call that passes false for a parameter that `raise ... unless` tests
# has the value of an alias that a module two or three includes away
# defines; an alias in modules that only an unrelated class includes
# leaves the call raising, and the annotated return type holds

module Inner
  def other(p) = 7
  alias chk other
end

module Outer
  include Inner
end

class Base
  def chk(p)
    raise "bad" unless p
    1
  end
  def run = chk(false)
end

class Child < Base
  include Outer
end

p Child.new.run

module Deep3
  def other3(p) = 9
  alias chk3 other3
end
module Deep2
  include Deep3
end
module Deep1
  include Deep2
end

class Base3
  def chk3(p)
    raise "bad" unless p
    1
  end
  def run = chk3(false)
end

class Child3 < Base3
  include Deep1
end

p Child3.new.run

class Report; end

module FarInner
  def far(ok, msg) = :far
  alias check far
end
module FarOuter
  include FarInner
end
class Unrelated
  include FarOuter
end

class Checks
  def check(ok, msg)
    raise ArgumentError, msg unless ok
    true
  end

  #: (bool) -> Report
  def find(ok) = ok ? Report.new : check(false, "none")
end

p Checks.new.find(true).class
p Unrelated.new.check(false, "x")
begin
  Checks.new.find(false)
rescue ArgumentError => e
  p e.message
end
