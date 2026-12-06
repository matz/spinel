class C
  private
  def a = 1
  -> { public }.call
  def b = 2
end
p C.new.b
class D
  -> { private }.call
  def c = 3
end
begin; D.new.c; rescue NoMethodError; puts "priv"; end
class E
  private
  proc { public }.call
  def e = 4
end
p E.new.e
