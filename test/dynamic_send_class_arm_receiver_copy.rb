# A dynamic send's arm takes its own copy of the receiver; when that arm is a
# Class value's class method beside another class's own method, the call is
# left as written, and the copy still needs its scope (make san-check).
class Rec
  def self.find(id) = "rec#{id}"
end

class Box
  include Enumerable
  def initialize(xs) = @xs = xs
  def each(&b) = @xs.each(&b)
  def find(id) = "box#{id}"
end

class Holder
  def initialize(t) = @t = t
  def call(m, a) = @t.itself.send(m, a)
end

[:find, :to_s].each do |m|
  p Holder.new(Rec).call(:find, 1)
  p Holder.new(Box.new([1])).call(m, 2) rescue p $!.class
end
