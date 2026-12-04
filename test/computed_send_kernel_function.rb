m = :format
begin
  public_send(m, "%d", 1)
rescue NoMethodError => e
  p e.message[0, 30]
end
class A
  def go(name) = send(name, "%03d", 9)
end
p A.new.go(:format)
class B
  def format(*) = "mine"
  def go(name) = send(name, "%d", 1)
end
p B.new.go(:format)
t = :throw
p catch(:x) { send(t, :x, :thrown); :no }
r = :rand
srand(2)
p send(r, 5).is_a?(Integer)
m2 = :puts
send(m2, "via send")
# a subclass's def answers a send its superclass's method makes on self
class C
  def go(name) = send(name, "%d", 2)
end
class D < C
  def format(*) = "sub"
end
p D.new.go(:format)
# ...and Kernel's function on self's class without one, chosen by self's class at run time
p C.new.go(:format)
class E < D
end
class F < C
end
p E.new.go(:format)
p F.new.go(:format)
class G
  def say(name, s) = send(name, s)
end
class H < G
  def puts(s) = "own #{s}"
end
p H.new.say(:puts, "x")
G.new.say(:puts, "kernel puts")
