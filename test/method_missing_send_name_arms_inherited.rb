# A forwarding method_missing whose receiver inherits a method, or answers by
# an attribute, a name another class defines with a def: the send reaches it
# though the class that defines the inherited one is never held itself.
class Page
  def render(x) = "page #{x}"
end
class Card < Page
  attr_reader :payload
  def initialize = @payload = 7
  def keep = 1
end
class Note < Page
  def keep = 2
end
class Other
  def payload = "other"
  def keep = 3
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args) = @t.public_send(name, *args)
  def respond_to_missing?(n, p = false) = true
end
ts = [Card.new, Note.new]
f = Fwd.new(ts[ARGV.size])
p f.keep
p f.render(1)
p f.payload
p Other.new.payload, Other.new.keep
