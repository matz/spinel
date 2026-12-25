# A class that includes a second module with the same conversion method converts through the one live at each call.
module M
  def to_ary = [1, 2]
end
module N
  def to_ary = [3, 4]
end
module O
  def to_ary = ['x', nil]
end
class Q
  include M
end
class R < Q
end
def two(o)
  a, b = o
  p a, b
  [o].each { |x, y| p x, y }
  a, (b, c) = 0, o
  p b, c
  p((d, e = o).class, d)
end
two(Q.new)
two(R.new)
class Q
  include N
end
two(Q.new)
two(R.new)
class R
  include O
end
two(Q.new)
two(R.new)
x = [Q.new, R.new, 5]
x.each { |e| a, b = e; p a, b }
module Base
  def to_ary = [1, 2]
end
module Front
  def to_ary = super + [3]
end
class Pre
  include Base
end
a, b, c = Pre.new
p a, b, c
class Pre
  prepend Front
end
a, b, c = Pre.new
p a, b, c
module Conv1
  def to_ary = [1, 2]
  def to_s = 'm'
  def ==(o) = o == 1
  def to_proc = proc { |x| x + 1 }
  def to_hash = {a: 1}
  def each = yield(1)
  def coerce(o) = [o, 10]
  def <=>(o) = 1
  def ===(o) = o == 1
  def to_a = [5]
  def deconstruct = [1, 2]
end
module Conv2
  def to_ary = [3, 4]
  def to_s = 'n'
  def ==(o) = o == 2
  def to_proc = proc { |x| x + 2 }
  def to_hash = {a: 2}
  def each = yield(2)
  def coerce(o) = [o, 20]
  def <=>(o) = -1
  def ===(o) = o == 2
  def to_a = [6]
  def deconstruct = [3, 4]
end
class All
  include Conv1
end
def kw(a:) = a
def show(q)
  puts "#{q}"
  p q != 1, [1].map(&q), kw(**q), (3 + q), [*q]
  case 1 when q then p :one else p :other end
  for z in q do p z end
  case q
  in [a, b] then p a, b
  end
end
show(All.new)
class All
  include Conv2
end
show(All.new)
