# self.class.allocate, written out and sent by a run-time name, in a program
# where another class has an allocate of its own: an object of the method's
# class, which was typed as a boxed value and written as the object it is.
class Closed
  def self.allocate = raise(TypeError, "closed")
end

class Item
  attr_accessor :t
  def initialize(t = "x") = @t = t
  def self.title = "T"
  def blank = self.class.allocate
  def pair = [self.class.allocate, 1]
  def on(m) = self.class.send(m)
  def on_with(m, *args) = self.class.public_send(m, *args)
end
class Sub < Item; end

name = ARGV[0] || :allocate
begin
  Closed.allocate
rescue TypeError => e
  p e.message
end
i = Item.new
p i.blank.t, i.blank.class, Sub.new.blank.class
p i.on(name).class, i.on_with(name).t, i.on(ARGV[0] || :title)
p Sub.new.on(name).class, Sub.new.pair.map(&:class)
o = i.blank
o.t = 4
p o.t
