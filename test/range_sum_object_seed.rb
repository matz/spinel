class Range; def each; yield 1; p :second; yield 2; end; end
class Seed; def +(x); p x; self; end; end
p (1..3).sum(Seed.new) { |x| x * 2 }.class
