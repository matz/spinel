# super from an exception class into the methods Exception has of its own

class K < StandardError
  def detailed_message(highlight: false, **opts) = "<#{super}>"
  def inspect = "I:" + super
  def ==(o) = super || o == 1
  def backtrace = super || ["none"]
  def cause = super
end
class K2 < K
  def message = "changed"
  def inspect = "2" + super
end
x = K.new("own")
p x.detailed_message, x.inspect, x == x, x == K.new("own"), x == 1, x == 2, x.backtrace, x.cause
p K2.new("q").detailed_message, K2.new("q").inspect
begin
  begin; raise "in"; rescue; raise x; end
rescue K => e
  p e.cause, e.backtrace.class
end

# (a message in full, where the class changes nothing else)
class F < StandardError
  def full_message(highlight: false, order: :top) = "[" + super + "]"
end
p F.new("own").full_message.include?("own (F)")

class G < StandardError
  def detailed_message(highlight: false) = "g " + super(highlight: highlight)
end
p G.new("m").detailed_message

# the keywords reach Exception's method
class KwA < StandardError
  def initialize(m, x) = (super(m); @x = x)
  attr_reader :x
  def detailed_message(highlight: false) = "a " + super(highlight: highlight)
end
class KwB < StandardError
  def detailed_message(highlight: false, **) = "b " + super
end
class KwC < StandardError
  def detailed_message(**o) = "c " + super(highlight: 1)
end
class KwD < StandardError
  def full_message(highlight: false, order: :top) = "d " + super(highlight: highlight, order: order)
end
p KwA.new("m", 1).detailed_message(highlight: true), KwA.new("m", 1).detailed_message
p KwB.new("m").detailed_message(highlight: true)
begin
  KwC.new("m").detailed_message
rescue ArgumentError => e
  puts e.message
end
p KwD.new("m").full_message(highlight: true).include?("\e[1m")
