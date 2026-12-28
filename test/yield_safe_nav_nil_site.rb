# `yield&.abs` answers nil at a call whose block answers nil, where another
# call's block answers a number: the Integer or Float the call is typed by
# holds that nil, whatever takes the value.
def abs = yield&.abs
def floor = yield&.floor
def length = yield&.length
def index(x) = yield&.index(x)
def fdiv(n) = yield&.fdiv(n)
p abs { -3 }, abs { nil }
p floor { 2.7 }, floor { nil }
p length { "abc" }, length { nil }, length { "" }
p index("n") { "banana" }, index("n") { nil }, index("z") { "banana" }
p fdiv(2) { 7 }, fdiv(2) { nil }

# (the nil site first)
def round = yield&.round
p round { nil }, round { 2.6 }

# a chain, and a block handed on
def chain = yield&.abs&.succ&.to_f
def through = abs { yield }
def by_name(&b) = abs(&b)
p chain { -3 }, chain { nil }
p through { -3 }, through { nil }
p by_name { -3 }, by_name { nil }

# what takes the value
class Taker
  attr_reader :n
  def set = @n = yield&.abs
  def ary = [yield&.abs, 1]
  def cond = yield&.abs ? "some" : "none"
  def str = "<#{yield&.abs}>"
  def dflt = yield&.abs || 5
  def blk = 1.then { yield&.abs }
  def loc
    x = yield&.abs
    x += 1 if x
    x
  end
  def pat
    case yield&.abs
    in nil then "nil"
    in Integer => i then "int #{i}"
    end
  end
end
t = Taker.new
t.set { -4 }
p t.n
t.set { nil }
p t.n
p t.ary { -4 }, t.ary { nil }
p t.cond { -4 }, t.cond { nil }
p t.str { -4 }, t.str { nil }
p t.dflt { -4 }, t.dflt { nil }
p t.blk { -4 }, t.blk { nil }
p t.loc { -4 }, t.loc { nil }
p t.pat { -4 }, t.pat { nil }

# the block runs once, and a nil answered is nil to what is called on it
def once
  v = yield&.abs
  puts "after"
  v
end
p once { puts "block"; nil }
p once { puts "block"; -3 }
begin
  p(abs { nil } + 1)
rescue NoMethodError => e
  puts e.message
end
