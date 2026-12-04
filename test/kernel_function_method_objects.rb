f = method(:format)
p f.call("%d-%s", 5, "x")
s = method(:sprintf)
p s.call("%05.1f", 3.14159)
pf = method(:printf)
pf.call("%s!\n", "hey")
t = method(:throw)
p catch(:t) { t.call(:t, 1); 2 }
r = method(:raise)
begin
  r.call(ArgumentError, "bad")
rescue ArgumentError => e
  p e.message
end
srand(1)
rd = method(:rand)
p rd.call(10).is_a?(Integer)
sl = method(:sleep)
p sl.call(0)
p method(:format).owner, method(:throw).owner, method(:rand).owner
p ["%d", "%x"].map { |fmt| method(:format).call(fmt, 255) }
def call_it(m, *a) = m.call(*a)
p call_it(method(:format), "%d-%s", 1, "x")
p call_it(method(:sprintf), "%03d", 7)
