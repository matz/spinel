# A conditional one of whose arms is `yield`, handed to a builtin, where the
# call sites' blocks answer different types.
def either
  t = []
  t << (block_given? ? yield : 1)
  t
end
p either { 2 }, either { "a" }, either

def pushed(c)
  t = [0]
  t.push(c ? yield : 1)
  t
end
p pushed(true) { 2 }, pushed(true) { "a" }, pushed(false) { :b }

def modified(c)
  t = []
  t << (yield if c)
  t
end
p modified(true) { "a" }, modified(true) { 2 }, modified(false) { 3 }

def appended(c)
  t = +""
  t << (c ? yield : "d")
  t
end
p appended(true) { "a" }, appended(true) { 98 }, appended(false) { "c" }

# the same with one site's block forwarded by a subclass
class Base
  def each_value
    t = []
    [1].each { |x| t << (block_given? ? yield(x) : x) }
    t
  end
end
class Forwarder < Base
  def each_value(...) = super
end
p Forwarder.new.each_value { |x| x.to_s }, Base.new.each_value { |x| x + 1 }
