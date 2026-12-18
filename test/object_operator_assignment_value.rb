class Base
  def +(o) = Child.new
end
class Child < Base
end

x = Base.new
y = (x += 1)
p y.class, x.class

class Same
  def +(o) = Same.new
end
s = Same.new
t = (s += 1)
p t.class, s.class

class Coin
  def -(o) = Silver.new
end
class Gold < Coin
  def -(o) = Gold.new
end
class Silver < Coin
end

w = [Coin.new, Gold.new].last
z = (w -= 1)
p z.class, w.class
w = Coin.new
z = (w -= 1)
p z.class, w.class

class Odd
  def -(o) = 1
end
class OddSub < Odd
  def -(o) = "s"
end
o = [Odd.new, OddSub.new].last
q = (o -= 1)
p q
