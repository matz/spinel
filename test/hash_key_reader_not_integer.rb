# A hash read by attr_reader or a Struct member is converted to an Integer, or raises TypeError.
class R1
  attr_reader :hash
  def initialize(h) = @hash = h
  def eql?(o) = true
end
class R2
  attr_reader :hash
  def initialize = @hash = 2.5
  def eql?(o) = true
end
class R3
  attr_reader :hash
  def initialize = @hash = "s"
end
class R4
  attr_reader :hash
  def initialize = @hash = [1]
  def eql?(o) = true
end
class R5
  attr_reader :hash
  def initialize = @hash = :a
  def eql?(o) = true
end
def try
  p yield
rescue TypeError => e
  puts e.message
end
try { h = {}; h[R1.new("x")] = 1; h.size }
try { h = {}; h[R2.new] = 1; h[R2.new] = 2; h.size }
try { h = {}; h[R4.new] = 1; h.size }
try { h = {}; h[R5.new] = 1; h.size }
try { { R1.new("y") => 1 }.size }
try { [R2.new, R2.new].uniq.size }
St = Struct.new(:hash) do
  def eql?(o) = true
end
h = {}
begin
  h[St.new("a")] = 1
  p h.size
rescue TypeError => e
  puts e.message
end
Tt = Struct.new(:hash, :b) do
  def eql?(o) = true
end
h = {}
h[Tt.new(5, 1)] = 1
h[Tt.new(5, 2)] = 2
p h.size
Dt = Data.define(:hash) do
  def eql?(o) = true
end
h = {}
begin
  h[Dt.new("q")] = 1
  p h.size
rescue TypeError => e
  puts e.message
end
