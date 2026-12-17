# nil % 3.0 raises NoMethodError, as nil % 3 and nil - 3.0 do, also where
# the receiver may hold an Array.
x = nil
p((x % 3.0 rescue $!.class))
p((x % 3 rescue $!.class))
p((x - 3.0 rescue $!.class))
def f(x) = x % 3.0
p f(2.5)
p((f(nil) rescue $!.class))
p((f(nil) rescue $!.message))
p((f([1, 2]) rescue $!.class)) if ARGV.size > 99
p((f(:s) rescue $!.class))
p f(7)
p f(2r)
p(("%.1f" % 3.0))
