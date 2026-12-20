# An instance variable that no initialize sets is nil until a method writes
# it. A conversion called on the nil runs NilClass's method where the
# variable's class defines a method of the same name.
class Writer
  def to_s = "w"
  def inspect = "I"
  def to_i = 3
  def to_f = 2.5
  def to_a = [1]
  def to_h = { a: 1 }
  def hash = 5
end

class Hold
  attr_reader :wr

  def set! = @wr = Writer.new
  def own_s = @wr.to_s
  def own_i = @wr.to_i

  def own_inspect
    w = @wr
    w.inspect
  end
end

[true, false].each do |s|
  h = Hold.new
  h.set! if s
  p h.wr.to_s, h.wr.inspect, h.wr.to_i, h.wr.to_f, h.wr.to_a, h.wr.to_h
  p h.wr.hash == nil.hash, h.wr.to_s.size, h.wr.to_s + "x"
  p h.own_s, h.own_i, h.own_inspect
  puts "<#{h.wr}>"
end
