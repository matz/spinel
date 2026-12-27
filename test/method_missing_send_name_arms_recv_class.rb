# A method_missing forwarding to a receiver of known classes takes no arm for
# a name only another class defines: the send raises NoMethodError for it, as
# its default does, and a subclass's method, a builtin's and one the receiver
# answers through its own method_missing are still reached.
class Page
  def render(x) = "page #{x}"
end
class Card < Page
  def title = "card"
end
class Other
  def scale(v) = v * 2
end
class Fwd
  def initialize(t) = @t = t
  def method_missing(name, *args) = @t.public_send(name, *args)
  def respond_to_missing?(n, p = false) = true
end
class Echo
  def method_missing(name, *args) = [name, args]
  def respond_to_missing?(n, p = false) = true
end
pages = [Page.new, Card.new]
f = Fwd.new(pages[ARGV.size + 1])
p f.render(1)
p f.title
p f.hash == f.hash, f.frozen?
begin
  f.scale(3)
rescue NoMethodError => e
  puts e.message
end
p Other.new.scale(4)
begin
  Fwd.new(pages[0]).title
rescue NoMethodError => e
  puts e.message
end
class Fwd2
  def initialize(t) = @t = t
  def method_missing(name, *args) = @t.public_send(name, *args)
  def respond_to_missing?(n, p = false) = true
end
g = Fwd2.new(ARGV.empty? ? Echo.new : Card.new)
p g.scale(5)
p g.title
class Fwd3
  def initialize(t) = @t = t
  def method_missing(name, *args) = @t.public_send(name, *args)
  def respond_to_missing?(n, p = false) = true
end
h = Fwd3.new(ARGV.empty? ? "abc" : Card.new)
p h.length, h.upcase
