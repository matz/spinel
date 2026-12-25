# What runs ahead of a call on a held class that raises: the keywords, a `**` operand's conversion, an unset variable.
class Held
  @@none = Regexp
  def initialize(k) = @k = k
  def linear = @k.linear_time?("a", zork: 1)
  def compiled = @k.compile("a", zork: (puts "value"; 1), blah: 2)
  def built = @k.new("a", zork: 1)
  def spread(h) = @k.compile("a", **h)
  def unset = @@none.compile("a", timeout: @@missing)
  def self.time(k) = (@@time = k; @@time.at(@@missing))
  def label = @k.name
end
def attempt
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end
h = Held.new(Regexp)
p h.label
attempt { h.linear }
attempt { h.compiled }
attempt { h.built }
attempt { h.spread({ zork: 1 }) }
attempt { h.spread(1) }
attempt { h.unset }
attempt { Held.time(String) }

# A Thread made through a class that a call gives back.
def make(k) = k.new { 7 }
def joined(x) = x.join
t = make(Thread.itself)
p joined(t).class, t.value, joined(["a", "b"])
