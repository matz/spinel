# a write no writer takes is NoMethodError where it runs, not a refused program

def t
  yield
  p :no
rescue NoMethodError => e
  puts e.name, e.message.lines[0]
end

def v(x)
  puts "v #{x}"
  x
end

$x = 0
t { nil.a, $x = v(1), v(2) }
t { $x, nil.b = v(3), v(4) }
p $x
t { nil[0], $x = 1, 2 }
t { 1.5[0], $x = 1, 2 }
t { $x, true[v(0)] = v(5), v(6) }
p $x
t { a, (nil.c, d) = 1, [2, 3] }
t { a, (nil[1], d) = 1, [2, 3] }
t { o = Object.new; o.e += v(1) }
t { o = Object.new; o.f ||= 1 }
t { o = [nil, Object.new][ARGV.size]; o.g += 1 }
t { o = [Object.new, 1][ARGV.size]; o.g -= 1 }
t { n = 5; n[0] += v(1) }
t { n = 5; n[v(1)] -= 1 }
t { r = (o = Object.new; o.h += 1); p r }
t { r = (n = 7; n[2] *= 3); p r }

class Has
  attr_accessor :i
end
t { h = Has.new; h.i = 1; h.i += 2; p h.i }

# the Integer's bit is read and the operator runs before the missing `[]=`, the receiver and the key once
def five = (puts("recv"); 5)
def none = (puts("recv"); nil)
def w
  yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end
w { n = 5; n[0] /= 0 }
w { n = 0; n[0] **= -1 }
w { n = 5; n[0] += "a" }
w { n = 5; n[0] += nil }
w { five[v(0)] += v(1) }
w { n = [1].find { |x| x > 5 }; n = 3 if ARGV.size > 5; n[0] += v(1) }
w { none[0], $x = 1, 2 }
w { $x, none.foo = 1, 2 }

# a target's receiver and index go before the right side also where the assignment's value is used
def nn = (puts("nn"); nil)
def k(i = 0) = (puts("key"); i)
def tail = (nn[0], x = v(1), v(2))
def tail_two = (nn[0], nn.b = v(1), v(2))
def tail_nested = ((five[k], y), x = [v(1), v(3)], v(2))
def tail_splat = (x, *nn[0] = v(1), v(2))
def tail_key = (nn[puts("nk")], x = v(1), v(2))
w { tail }
w { tail_two }
w { tail_nested }
w { tail_splat }
w { tail_key }
w { -> { nn[k(1)], x = v(1), v(2) }.call }
w { r = (x, five[k] = v(1), v(2)); p r }

# a receiver or an index that may raise does so ahead of the right side
z = 0
w { nil[1 / z], x = (p :rhs), 2 }
w { [1][1 / z], x = (p :rhs), 2 }
w { h = {1 => 1}; h[1 % z], x = (p :rhs), 2 }
def quot(z) = (nil[1 / z], x = (p :rhs), 2)
w { quot(z) }
# a nil Integer index raises nothing until the store, after the right side
key = ARGV.empty? ? nil : 1
w { nil[key], x = (p :rhs), 2 }

# the error of a missing `[]=` holds the key and the value, the operator's result for the op form
def a
  yield
rescue NoMethodError => e
  p e.args
end
a { nil[0], x = 1, 2 }
a { x, *nil[0] = 1, 2, 3 }
a { for nil[0] in [9]; end }
a { 5[0] += 1 }
a { 5[1] -= 2 }
a { true["k"], x = "s", 2 }
# a key that holds nil waits for the right side too
none = [1, 2].find { |i| i > 5 }
a { nil[none], x = (p :rhs), 2 }

# in a value, a receiver which leaves goes before the index, and an index which only raises or holds nil builds
def say(s, x) = (puts(s); x)
def never(s)
  puts s
  raise ArgumentError, s
end
list = [1, 2]
c0 = ARGV.empty?
[1].each { z = (x, (c0 ? (break 77) : list)[(puts "J")] = 4, 5) }
def leaves(list, c0) = (x, (c0 ? (return 7) : list)[(puts "K")] = 4, 5)
p leaves(list, c0)
w { h = {"k" => 1}; z = (y, (x, h[never("J")]) = 1, [2, 8]) }
def index(i) = i > 5 ? nil : i
a { z = (5[index(9)], x = say("value", 1), 2) }

# an index which leaves does so ahead of the right side
[1].each { nil[(c0 ? (next 7) : 0)], x = say("unreached", 1), 2 }
[1].each { z = (x, nil[(c0 ? (break 7) : 0)] = say("unreached", 1), 2) }
p :left

# in a value, a part that jumps or raises does not go ahead of an earlier one which only raises
class Ox
  attr_accessor :v
end
def boom(s)
  puts s
  raise ArgumentError, s
end
a = [[1], [2]]
b = Ox.new
yes = [1, 2].size == 2
%i[brk nxt thr].each do |way|
  r = catch(:t) do
    begin
      [1].each do
        case way
        when :brk then z = (a[boom("J")], y, (yes ? (break) : b).v = [4, 5])
        when :nxt then z = (a[boom("K")], y, (yes ? (next) : b).v = [4, 5])
        else z = (a[throw(:t, "T")], y, (yes ? (break) : b).v = [4, 5])
        end
      end
      "none"
    rescue ArgumentError => e
      e.message
    end
  end
  p r
end
def m(a, b, f)
  z = (a[nil.foo], (f ? (return 7) : b).v = 4, 5)
  z
end
begin
  p m(a, b, true)
rescue NoMethodError => e
  puts e.message
end
begin
  z = (nil[boom("L")], x = (puts "R"), 2)
rescue ArgumentError => e
  puts e.message
end
begin
  z = (nil[nil.foo], b.v = boom("X"), 2)
rescue NoMethodError => e
  puts e.message
end
