# A class value whose class has no equal? of its own compares by identity beside one that has.
class A
  X = 1
  @a = 7
  def self.equal?(*a) = [:own, a].itself
  def x = 1
end
class C
  @a = 8
end
def t = yield rescue puts("#{$!.class}: #{$!.message}")
def f(k) = k.equal?(3)
t { p f(A) }
t { p f(C) == C.equal?(3) }
[A, C].each { |k| t { p k.equal?(3).class } }
