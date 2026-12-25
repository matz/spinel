# A key's own hash, a method's or a reader's, with eql? or without, is converted by to_int: an Integer of any size, a Float, or a TypeError.
class ByMethod
  def initialize(h) = @h = h
  def hash = [@h, 1][0]
  def eql?(o) = true
end
[1.5, 1e30, 2**80, "a", nil, :s, 2r, Float::NAN].each do |v|
  h = { ByMethod.new(v) => 1 }
  p h[ByMethod.new(v)]
rescue => e
  puts "#{e.class}: #{e.message}"
end
class ByReader
  attr_reader :hash
  def initialize(h) = @hash = h
  def eql?(o) = true
end
[1.5, 1e30, 2**80, "a", nil, :s, 2r, Float::NAN, 7].each do |v|
  h = { ByReader.new(v) => 1 }
  p h[ByReader.new(v)]
rescue => e
  puts "#{e.class}: #{e.message}"
end
class ByFloat
  attr_reader :hash
  def initialize(h) = @hash = h
  def eql?(o) = true
end
def t(x)
  h = { ByFloat.new(x) => 1 }
  p h[ByFloat.new(x)]
rescue => e
  puts "#{e.class}: #{e.message}"
end
t(1.5)
t(1e30)
t(Float::NAN)
t(Float::INFINITY)
class ByBig
  attr_reader :hash
  def initialize(h) = @hash = h
  def eql?(o) = true
end
h = { ByBig.new(2**80) => 1 }
p h[ByBig.new(2**80)]
class R1
  attr_reader :hash
  def initialize(h) = @hash = h
end
h = {}
h[R1.new(3)] = 1
p h.size
begin
  h[R1.new("a")] = 2
  p :no_error
rescue TypeError => e
  puts e.message
end
S1 = Struct.new(:hash)
h = { S1.new(3) => 1 }
p h[S1.new(3)], h[S1.new(4)]
begin
  h[S1.new("a")] = 1
rescue TypeError => e
  puts e.message
end
D1 = Data.define(:hash, :x)
k = { D1.new(hash: 5, x: 1) => 2 }
p k[D1.new(hash: 5, x: 1)], k[D1.new(hash: 5, x: 2)]
class M < StandardError
  attr_reader :hash
  def initialize(h) = @hash = h
end
begin
  p({ M.new("a") => 1 }.size)
rescue TypeError => e
  puts e.message
end
class Par
  attr_reader :hash
  def initialize(h) = @hash = h
end
class Kid < Par
end
a = Kid.new(2)
h = { a => 1 }
p h[a], h[Kid.new(2)], [a, a].uniq.size
begin
  [Kid.new("q"), a].uniq
  p :none
rescue TypeError => e
  puts e.message
end
