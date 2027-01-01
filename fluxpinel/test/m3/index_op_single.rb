a = [2, 3.0]
i = 0
p a[i] += (i = 1)
p a[-1] *= 2.0
p a
saved = a
p a[0] += (a = [7]; GC.start; a[0])
p saved, a
h = { "x" => "ab" }
p h["x"] += "cd"
p h
class Cell
  def [](i)
    p [:get, i]
    5
  end
  def []=(i, value)
    p [:set, i, value]
    :ignored
  end
end
p Cell.new[2] *= 3
a = [1]
begin
  a[0] += (a.freeze; 2)
rescue FrozenError
  p :frozen
end
a = [5]
def change_writer(a)
  def a.[]=(i, value)
    p [:singleton, i, value]
  end
  2
end
p a[0] += change_writer(a)
p a
