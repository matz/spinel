# An abstract method that only raises answers nothing, not nil: the
# subclasses' small immutable object stays a by-value struct.
class Dflt
  attr_reader :a, :b
  def initialize(a, b); @a = a; @b = b; end
end

class Base
  def defaults
    raise NotImplementedError, "#{self.class} must implement defaults"
  end

  def total = defaults.a + defaults.b
end

class One < Base
  def defaults = Dflt.new(1, 2)
end

class Two < Base
  def defaults = Dflt.new(3, 4)
end

[One.new, Two.new].each { |m| p m.total }
begin
  Base.new.total
rescue NotImplementedError => e
  p e.message
end
