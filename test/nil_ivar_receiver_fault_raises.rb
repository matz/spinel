# spinel: gc-stress
# A call through an @ivar before the method that assigns it has run: the
# receiver is nil, and the call raises NoMethodError, which a rescue takes.
# The stores ahead of the call keep their values in the rescue, the ensure
# runs once, and the program goes on allocating afterwards.

P = Struct.new(:a)

class Box
  attr_accessor :v
  def initialize = (@v = 1)
  def m(x) = @v + x
end

class Holder
  def setup
    @o = Box.new
    @h = {}
    @h[1] = 2
    @s = {}
    @s["k"] = 2
    @st = P.new(4)
  end
  def read = @o.v
  def write = (@o.v = 3)
  def call = @o.m(1)
  def hash_store = (@h[1] = 5)
  def str_hash_store = (@s["k"] = 6)
  def member = @st.a
end

$ensured = 0
def attempt(h, kind)
  x = 0
  $g = 0
  r = nil
  begin
    x = 11
    $g = 12
    r = case kind
        when 0 then h.read
        when 1 then h.write
        when 2 then h.call
        when 3 then h.hash_store
        when 4 then h.str_hash_store
        else h.member
        end
    x = 99
  rescue NoMethodError => e
    p [kind, e.class, x, $g, r]
  ensure
    $ensured += 1
  end
  r
end

h = Holder.new
6.times { |k| attempt(h, k) }
p $ensured
GC.start
strs = Array.new(200) { |i| "s#{i}" }
p strs.last
h.setup
p (0...6).map { |k| attempt(h, k) }
p $ensured
