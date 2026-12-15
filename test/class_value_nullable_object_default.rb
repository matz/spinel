# The class method returns a plain number, but the same switch can call
# Object's method on a class without an override. Its nil must survive.
class Object
  def rank(flag) = flag ? 7 : nil
  def rate(flag) = flag ? 2.5 : nil
end

class Ranked
  def self.rank(flag) = flag ? 4 : 5
end
class String
  def self.rate(flag) = flag ? 1.5 : 0.5
end
class Other
end

def read_rank(k, flag) = k.rank(flag)
def read_rate(k, flag) = k.rate(flag)

p read_rank(Ranked, false), read_rank(Other, true), read_rank(Other, false)
p read_rate(String, true), read_rate(Other, true), read_rate(Other, false)
