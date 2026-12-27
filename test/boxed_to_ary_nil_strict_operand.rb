# An Array operator's operand known only at run time whose #to_ary answers
# nil is CRuby's TypeError naming that answer, as for a typed operand:
# + - | & concat product union difference convert strictly.
class Box
  def initialize(v) = @v = v
  def v = @v
end
class Src
  def initialize(items) = @items = items
  def to_ary
  end
end
class Arr
  def to_ary = [7]
end
def t
  yield
rescue => e
  p e.message
end
s = Box.new(Src).v.new(nil)
t { [0].concat(s, [3]) }
t { [0] + s }
t { [0] - s }
t { [0] | s }
t { [0] & s }
t { [0].product(s) }
t { [0].union(s) }
t { [0].difference(s) }
t { p [0] + [Arr.new, 1][0] }
t { puts [s, 1][0].class }
