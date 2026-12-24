# `self.class.m` where the class methods of the name answer a value or nil.
class A
  def self.flag = 1
  def flag = self.class.flag
end
class A2 < A
  def self.flag = [1][0]
end
class B
  def self.flag = nil
  def flag = self.class.flag
end
class C
  def self.flag = 2
  def flag = self.class.flag
end
p A.new.flag, A2.new.flag, B.new.flag, C.new.flag

class D
  def self.rate = 1.5
  def rate = self.class.rate
end
class D2 < D
  def self.rate = [2.5][1]
end
class E
  def self.rate = 0.5
  def rate = self.class.rate
end
p D.new.rate, D2.new.rate, E.new.rate

# The same call as a statement, whose value nothing reads.
class F
  def self.k = 1
  def self.add(x) = x + 1
  def self.each_one = yield(1)
  def u
    self.class.k
    self.class.add(2)
    self.class.each_one { |q| q }
    :done
  end
end
class G
  def self.k = [1][0]
  def self.add(x) = [x][0]
  def self.each_one = [1][0]
end
p F.new.u, G.k, G.add(3), G.each_one
