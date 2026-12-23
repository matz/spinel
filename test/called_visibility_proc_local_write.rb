class A
  proc { begin; private; ensure; x = puts("e"); p x if ARGV.any?; end }.call
  def e = 4
end
p((A.new.e rescue :priv))
y = 10
class B
  y = 1
  -> { z = y + 1; private; p z }.call
  def f = 5
  p y
end
p((B.new.f rescue :priv))
class C
  lambda { a, b = 1, 2; public; p [a, b] }.call
  private
  proc { w = 3; w += 1; protected; p w }.call
  def g = 6
end
p((C.new.g rescue :prot))
p y
