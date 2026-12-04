# Data.define and Struct.new called on a value that holds Data or Struct (an
# Array's element, a parameter, an instance variable, a local that may be
# nil) make their class as the call on the constant does; any other value
# answers the call as written.
p [Data, 1][0].define(:a).new(a: 1).a

def id(v) = v
pt = id(Data).define(:x, :y)
p pt.new(x: 1, y: 2)
p pt.new(x: 3, y: 4).x

k = Data
k = nil if ARGV.size > 99
sized = k.define(:w, :h) do
  def area = w * h
end
p sized.new(w: 3, h: 4).area
p sized.members

class Holder
  def initialize(b) = @b = b
  def make = @b.define("name")
end
p Holder.new(Data).make.new(name: "n").name

pair = [Struct, 1][0].new(:l, :r)
s = pair.new(1, 2)
p s.l + s.r
p s.to_a

class Maker
  def self.define(*names) = [:maker, names]
end
[Data, Maker].each { |b| p b.define(:z).class }

begin
  [String, 1][0].define(:a)
rescue NoMethodError => e
  p e.message
end
