# Check each protected owner only when its method is called. A refused
# writer still follows the RHS, and a short circuit skips both.
class Base
  def fill(o)
    o.slot ||= ($events << :rhs; 7)
  end

  def change(o)
    o.slot &&= ($events << :rhs; 9)
  end
end
class Reader < Base
  protected
  attr_reader :slot
end
class Writer < Reader
  def initialize(v) = (@slot = v)
  def value = @slot
  protected
  attr_writer :slot
end
$events = []
w = Writer.new(nil)
r = Reader.new
p(r.change(w))
begin
  r.fill(w)
rescue NoMethodError => e
  p e.name
end
p $events, w.value
p w.fill(w)
p r.fill(w)
p w.change(w)
p $events, w.value
