# A local that an arm of its value gives a container an object holds too: the accessor of each class still takes the
# Hash a program hands it.

class Box
  attr_reader :rows
  def initialize = @rows = {}
  def push(k, v) = @rows[k] << v
end

class Kept
  attr_reader :rows
  def initialize = @rows = {}
  def add(k, a) = @rows[k] = a
end

class KeptSub < Kept
end

class Shelf
  attr_accessor :rows
  def initialize = self.rows = {}
  def add(k, a)
    rows[k] = a
  end
end

class Memo
  def rows = @rows ||= {}
end

Row = Struct.new(:rows)

a = [1]
b = [2]
r = Box.new
t = ARGV.empty? ? r.rows : {}
t[:y] = b
r.push(:y, "s")
p b, t
s = KeptSub.new
s.add(:y, b)
r = Shelf.new
r.add(:x, a)
h = {}
r.rows = h
c = [3]
h[:z] = c
p r.rows
s = Row.new({})
s.rows[:x] = a
s.rows[:x] << "s"
p s
r = Memo.new
r.rows[:x] = a
p r.rows

# the container comes through a lambda's answer or instance_variable_get
def answered(v)
  loop { return { 8 => v } }
end
raw = { a: 1 }
get = -> { raw }
from_lambda, = [answered(get.call)]
v = ARGV.empty? ? { b: 1 } : from_lambda[8]
v.transform_values! { |e| [e] }
p v

def held(v)
  loop { return { 8 => v } }
end

class Holder
  def initialize(r) = @rows = r
end
holder = Holder.new({ "k" => 1 })
from_ivar, = [held(holder.instance_variable_get(:@rows))]
w = ARGV.empty? ? {} : from_ivar[8]
w["k"] = "s"
p w
