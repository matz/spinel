# A builtin's Method inspects as CRuby writes a C method's: its receiver's
# class, the owner after it where they differ, and the parameters as `_` and
# `*`, not the wrapper Spinel calls it through.
p 1.method(:+), "x".method(:upcase), "x".method(:center), 1.method(:to_s), "x".method(:start_with?)
class SB < String; end
p SB.new("a").method(:upcase)
p :s.method(:to_proc).inspect
