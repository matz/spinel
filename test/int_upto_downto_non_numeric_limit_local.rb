# Integer#upto / #downto with a limit that is no number, held in a local or
# written as a parenthesized expression: CRuby's comparison ArgumentError,
# raised after the receiver is evaluated and before the block runs.
s = "A"
p((1.upto(s) { |x| p x } rescue $!.class))
p((1.downto(s) { |x| p x } rescue $!.class))
p((1.upto((s; "B")) { |x| p x } rescue $!.message))
sym = :z
p((3.downto(sym) { |x| p x } rescue $!.message))
n = nil
p((1.upto(n) { |x| p x } rescue $!.message))
a = [1]
p((1.upto(a) { |x| p x } rescue $!.message))
t = true
p((2.downto(t) { p :never } rescue $!.message))
begin
  1.upto(s) { |x| p x }
rescue ArgumentError => e
  p e.message
end
begin
  5.downto(s) { p :never }
rescue ArgumentError => e
  p e.message
end
def count_to(lim)
  r = []
  1.upto(lim) { |i| r << i }
  r
end
p((count_to("Z") rescue $!.message))
def side
  p :recv
  1
end
p((side.upto(s) { } rescue $!.message))
k = 3
p((1.upto(k) { |x| p x }))
lim = k > 0 ? -1.3 : "x"
-3.upto(lim) { |x| p x }
2.downto(lim) { |x| p x }
lim2 = k > 5 ? 1 : "x"
p((1.upto(lim2) { |x| p x } rescue $!.message))
p((1.upto(s).to_a rescue $!.message))
e = 1.downto(s)
p((e.each { } rescue $!.message))
p((1.upto(s).map { |x| x } rescue $!.message))
