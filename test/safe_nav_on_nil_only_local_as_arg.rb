# A call through `&.` on a local or parameter that only ever holds nil
# answers nil, passed as an argument to a parameter that is a String, an
# Integer or a Float elsewhere.
def show(v) = p(v)
show("x") if ARGV.size > 99

r = nil
show(r&.size)
show(r&.first(1))
cnt = [1]
show(r&.min(*(cnt.clear)) { |x, y| x <=> y })
p cnt

def g(r) = show(r&.size)
g(nil)

def num(v) = p(v)
num(1)
num(r&.to_s)
num(r&.first(1))

def flt(v) = p(v)
flt(1.5) if ARGV.size > 99
flt(r&.first(1))
