# A rest forwarded to a builtin on a value of more than one class, at a
# count the method does not take: the value's own class raises, an
# ArgumentError worded by its counts where it has the method, and
# NoMethodError where it has none (a String's first, to_a, sort and max).
def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
def fst(t, *a) = t.first(*a)
def toa(t, *a) = t.to_a(*a)
def srt(t, *a) = t.sort(*a)
def mx(t, *a) = t.max(*a)
def del(t, *a) = t.delete(*a)
def mk(i) = [[3, 1, 2], 1..4, "hello"][i]
def mkd(i) = [[3, 1, 2], { 3 => 4 }, "hello"][i]
3.times do |i|
  show { fst(mk(i), 1, 2) }
  show { fst(mk(i), 2) }
  show { toa(mk(i), 1) }
  show { toa(mk(i)) }
  show { srt(mk(i), 1) }
  show { srt(mk(i)) }
  show { mx(mk(i)) }
  show { mx(mk(i), 1, 2) }
  show { del(mkd(i), 1, 2) }
  show { del(mkd(i)) }
  show { del(mkd(i), i == 2 ? "l" : 3) }
end
