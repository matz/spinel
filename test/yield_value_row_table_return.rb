# a method which returns a block's value returns a table of rows as the Array
class G
  def go(n) = yield([n + 0.5])
  def run(r) = go(1) { |a| r.push(a, a) }
end
r = []
G.new.run(r)
p r
p r.first

def pass = yield([2.5])
def outer = pass { |a| yield a }
def add(t) = outer { |a| t << a }
def top(t) = add(t)
t = []
top(t)
p t

def when_set(t, on)
  if on
    pass { |a| t.push(a) }
  end
end
u = []
when_set(u, true)
p u
