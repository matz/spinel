# A receiver whose class has its own method of a top-level method's name
# runs its own method, so a store the top-level method makes through its
# self is no reason to turn the call away.

public def put_item
  self[:x] = 1
  self
end

def store_label(v)
  self[:label] = v
  self
end
public :store_label

class Sink
  def put_item = "sink"
  def store_label(v) = "sink:#{v}"
end

class Wrap
  def initialize(s) = @s = s
  def go = @s.put_item
end

p Sink.new.put_item
p [Sink.new.put_item, Sink.new.store_label(2)]
p Sink.new.store_label("a")
p Wrap.new(Sink.new).go
def tail(s) = s.store_label(:t)
p tail(Sink.new)
s = Sink.new
p s&.put_item
