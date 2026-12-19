# insert, unshift and prepend on a table of rows and on an array of one
# class's objects keep it typed, taking each value as a push does; a row
# moved within its table is one of its own kind. A multiple assignment stores
# into such a table as a single []= does.
class Pt
  attr_reader :v

  def initialize(v)
    @v = v
  end
end

t = [[1, 2], [3]]
t.insert(1, t[0])
t.unshift(t.last)
t.prepend([8], [9])
t.insert(-1, [4])
t.insert(8, [5])
p t
u = [[1.5], [2.5]]
u[0], u[1], u[3] = u[1], u[0], [9.5]
p u
w = [[1], [2]]
w.unshift(*[[7], [8]])
p w

ps = [Pt.new(1), Pt.new(2), Pt.new(3)]
ps.insert(1, ps.last, Pt.new(9))
ps.unshift(ps.delete_at(2))
ps.insert(-2, Pt.new(4))
puts ps.map(&:v).inspect
begin
  ps.insert(-20, Pt.new(0))
rescue IndexError => e
  puts e.message
end

# A boxed index that may be a Range reads a narrowed table through the
# array boxed by reference: an element, or a slice of the same rows.
class Cols
  def initialize
    @cols = [[1.5], [2.5]]
  end

  def go(k)
    r = k > 0 ? 1 : (0..1)
    s = @cols[r]
    @cols.unshift([3.5])
    p s, @cols
  end
end
Cols.new.go(1)
Cols.new.go(0)

# A table each yields boxed takes a push and an unshift on the block's
# parameter; the parameter stays the boxed element it is bound to.
[[[1], [2]]].each do |tb|
  tb.unshift([0])
  tb << [3]
  p tb
end
