# A program's own method named like a Kernel function (loop, open, eval)
# answers a bare call where the lookup reaches it: a top-level def on main,
# a class's def in that class's methods. Elsewhere Kernel's function runs.
def loop
  yield 1
  yield 2
  :mine
end
r = loop { |x| p x }
p r

class Walker
  def loop
    yield :w
    :walker_loop
  end
  def open(path) = [:walker_open, path]
  def eval(src) = [:walker_eval, src]
  def go = [loop { |x| p x }, open("f"), eval("1 + 1")]
end
p Walker.new.go

# Plain defines no loop: its bare call meets the top-level def, which every
# object has (Object's private method), not Kernel's.
class Plain
  def go
    n = 0
    v = loop do
      n += 1
      break n * 10 if n == 3
    end
    v
  end
end
p Plain.new.go
