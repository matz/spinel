# The caller's block, forwarded to an Enumerator's find: its break, return and next.
def g(e, &b) = e.find(&b)
def s(e, *a, &b) = e.detect(*a, &b)
def an(e, &) = e.find(&)
p g([1, 2, 3].each) { |x| break x * 10 if x == 2 }
p s([1, 2, 3].each) { |x| break x * 10 if x == 2 }
p s([1, 2, 3].each, -> { 0 }) { |x| break x * 10 if x == 4 }
p an([1, 2, 3].each) { |x| break :b if x == 3 }
def ret(e)
  g(e) { |x| return [:ret, x] if x == 2 }
  :no
end
p ret([1, 2].each)
p ret([1].each)
p g([1, 2, 3].each) { |x| next true if x == 3; false }
p g([5, 6].each_with_index) { |x, i| i == 1 }
p g([5, 6].each_with_index) { |x| x == [6, 1] }
p g([5].each).class
p g((1..Float::INFINITY).each) { |x| x > 4 }
def twice(e, &b) = [e.find(&b), e.count]
n = 0
p twice([1, 2, 3].each) { |x| n += 1; x == 3 }, n
def ens(e, &b)
  e.find(&b)
ensure
  puts "ens"
end
p ens([1, 2].each) { |x| break :out if x == 1 }
def keep(e, &b) = (b ? e.find(&b) : :none)
p keep([1, 2].each), keep([1, 2].each) { |x| x == 2 }
