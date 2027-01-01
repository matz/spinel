# A name written bare in a block evaluated on a class that answers it on its
# own side, or on a value that does not: the class's method, or a NameError.
class Closed
  def self.tone = 1
end
class Other
  def self.tone = 2
end
class Box
  def hue = 5
end
def probe(o) = o.instance_eval { tone }
def tint(o) = o.instance_eval { hue }
def on_self(o) = o.instance_eval { self.tone }
def kind_of_error
  yield
rescue NameError => e
  [e.class, e.message[0, 40]]
end

p probe(Closed), probe(Other)
p kind_of_error { probe([1]) }
p kind_of_error { probe("s") }
p kind_of_error { probe(Box) }
p kind_of_error { probe(Closed) }
p tint(Box.new)
p kind_of_error { tint(Box) }
p on_self(Closed)
p kind_of_error { on_self(3) }
