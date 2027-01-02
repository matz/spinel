# spinel: gc-stress
# A send with a block reaches a private top-level def on any receiver.
class Plain; end
class Own
  def twice(x) = "own #{x}"
  def once = [:own, yield(1)]
end
class Hidden
  private def twice(x) = "hidden #{x}"
end
class Closed
  def self.twice(x) = "class #{x}"
end
class Missing
  def method_missing(name, *args) = [:missing, name, args]
  def respond_to_missing?(name, all = false) = true
end

def twice(x) = x * 2
def once = [yield(5), :after]
def maybe(&block) = block ? block.call(7) : :none
def gone(x) = x
class Object; remove_method :gone; end

def literal(r, a, &block) = r.send(:twice, a, &block)
def one(r, name, a, &block) = r.__send__(name, a, &block)
def none(r, name, &block) = r.__send__(name, &block)

receivers = [self, Plain.new, Plain, Closed, Own.new, Hidden.new, Missing.new, 3, "s", :a, nil, [1]]
receivers.each do |r|
  p literal(r, 4), one(r, :twice, 4), one(r, :twice, 4) { 1 }
  p(none(r, :once) { |v| v + 1 })
  p none(r, :maybe), none(r, :maybe) { |v| v + 1 }
end
p Plain.new.send(:twice, 4) { 1 }, 3.send(:once) { |v| v }

# return, break, next and captured variables in a literal block
def returning(r) = r.send(:once) { |v| return v * 4 }
def breaking(r) = r.send(:once) { |v| break v * 3 }
def nexting(r) = r.send(:once) { |v| next v * 2 }
def counting(r)
  n = 0
  s = "a"
  r.send(:once) { |v| n += v; s += "b" }
  [n, s]
end
[3, "s", nil, Plain.new, Own.new].each { |r| p returning(r), breaking(r), nexting(r), counting(r) }

# the same block on a public top-level def
public def open_once = [yield(5), :after]
def open_return(r) = r.open_once { |v| return v }
def open_count(r)
  n = 0
  r.open_once { |v| n += v }
  n
end
p open_return(3), open_count("s")

# the same block through a method that forwards it
def wrap(&block) = 3.send(:once, &block)
def outer(&block) = wrap(&block)
def anon(&) = "s".send(:once, &)
def open_wrap(&block) = 3.open_once(&block)
def wrap_return = (wrap { |v| return v * 4 }; :no)
def outer_return = (outer { |v| return v * 5 }; :no)
def open_wrap_return = (open_wrap { |v| return v * 6 }; :no)
def wrap_count
  n = 0
  wrap { |v| n += v }
  outer { |v| n += v }
  anon { |v| n += v }
  open_wrap { |v| n += v }
  n
end
p wrap_return, outer_return, open_wrap_return, wrap_count
p wrap { |v| break v * 3 }, wrap { |v| next v * 2 }
n = 0
wrap { |v| n += v }
p n

# a call with a receiver keeps the def private, and a removed def is gone
[-> { 3.twice(4) }, -> { one(3, :gone, 4) }, -> { one("s", :gone, 4) { 1 } }].each do |call|
  call.call
rescue NoMethodError => e
  puts e.message
end
