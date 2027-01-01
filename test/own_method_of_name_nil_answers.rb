# A name nil answers too, defined by every class the receiver may be: a nil receiver keeps NilClass's answer, and
# the program's `class` its own.
class Half
  def to_r = "1/2"
  def to_c = [1, 2]
  def frozen? = "half"
  def class = "wizard"
end

class Third
  def to_r = "1/3"
  def to_c = [1, 3]
  def frozen? = "third"
  def class = "rogue"
end

class Holder
  def initialize(part) = @part = part
  attr_reader :part
end

[Holder.new(Half.new), Holder.new(Third.new), Holder.new(nil)].each do |h|
  p h.part.to_r
  p h.part.to_c
  p h.part.frozen?
  p h.part.class
  puts h.part.class.inspect
end
