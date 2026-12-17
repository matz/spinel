# A lambda or proc a class body calls at once sets the default visibility
# of the defs after it also where the value of the call is read.
class D
  [-> { private }.call][0]
  def c = 3
end
begin; p D.new.c; rescue NoMethodError; puts "priv"; end
class D2
  x = -> { private }.call
  p x
  def c = 3
end
begin; p D2.new.c; rescue NoMethodError; puts "priv"; end
class E
  private
  @w = proc { public }.call
  def e = 4
  p @w
end
p E.new.e
class F
  h = { k: lambda { protected }.call }
  p h
  def f = 5
end
begin; p F.new.f; rescue NoMethodError; puts "prot"; end
module M
  $g = (-> { private }.call)
  def m = 6
end
class G; include M; end
begin; p G.new.m; rescue NoMethodError; puts "priv"; end
p $g
class H
  def h1 = 7
  y = [1, -> { private }.call, 2]
  p y
  def h2 = 8
end
p H.new.h1
begin; p H.new.h2; rescue NoMethodError; puts "priv"; end
