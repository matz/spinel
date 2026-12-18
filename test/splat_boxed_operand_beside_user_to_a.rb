# `[*arg]` of a parameter that callers pass a program object whose class
# defines to_a, and a String, nil, an Integer, a Hash or a Range: each
# spreads as CRuby's splat does.
class Holder
  def initialize(v) = @v = v
  def to_a = @v
end
class Reader
  attr_reader :v
  alias to_a v
  def initialize(v) = @v = v
end
class Plain
  def inspect = "#<Plain>"
end
def all(arg) = [*arg]
[nil, "s", 4, {a: 1}, (1..3), [5, 6], Plain.new].each { |v| p all(v) }
p all(Holder.new([7]))
p all(Holder.new(nil)).size
p all(Reader.new([8, 9]))
begin
  all(Holder.new(3))
rescue TypeError => e
  p e.message
end
