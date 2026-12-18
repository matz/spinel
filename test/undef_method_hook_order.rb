# Each callback observes its own undef. Raising stops the remaining names.
class Probe
  def left = 1
  def middle = 2
  def right = 3
  def test
    p middle()
  rescue NameError => e
    p e.name
  end
  def final
    p right()
  rescue NameError => e
    p e.name
  end
  def self.method_undefined(sym)
    p sym
    Probe.new.test
    Probe.new.final
    raise "halt" if sym == :middle
  end
end
Probe.new.test
Probe.new.final
begin
  class Probe
    undef_method :left, :middle, :right
  end
rescue RuntimeError => e
  p e.message
end
Probe.new.test
Probe.new.final
