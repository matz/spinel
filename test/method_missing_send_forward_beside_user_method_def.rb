# A method_missing that forwards by send with a run-time name, in a program
# where classes define their own `method`, answers each name as the Hash it
# forwards to does.
class Bag
  def method_missing(meth, *args, &block)
    store.send(meth, *args, &block)
  end

  private

  def store = (@store ||= {a: 1, b: 2})
end

class Probe
  def method(n) = [:probe, n]
end

class Gauge
  def method(n) = [:gauge, n]
end

class Widget
  def size = 0
end

o = [Bag.new, Widget.new, Probe.new, Gauge.new][ARGV.size]
p o.public_send("si" + "ze")
p o.public_send("ke" + "ys")
p o.public_send("fet" + "ch", :b)
p o.public_send("fet" + "ch", :z, 0)
p o.public_send("ma" + "p") { |k, v| [k, v * 10] }
p o.public_send("key" + "?", :a)
p o.public_send("to" + "_a")
begin
  o.public_send("nope" + "_x")
rescue NoMethodError => e
  p e.class
end
