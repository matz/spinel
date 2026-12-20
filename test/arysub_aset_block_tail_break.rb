# A block whose last statement is `m[0] = 1` on an Array subclass
# instance, and which can break, answers the element's value.
class MyA < Array; end
m = MyA.new([5])
x = (m[0] = 1)
p x, m
def t = yield
p(t { m[0] = 2 })
t { break true if ARGV.size > 99; m[0] = 3 }
p m
