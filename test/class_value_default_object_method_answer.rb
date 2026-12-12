# A boxed receiver that can be a class value answers a program's Object
# method for a class value with no class method of that name: the answer is
# boxed once, in the method's own type, beside a module's raising class
# method of the same name.
class Object
  def kf = [1, "a"]
  def ki = 7
  def ks = "s#{ki}"
  def kn = nil
end
module A
  def self.kf = raise("x")
  def self.ki = raise("x")
  def self.ks = raise("x")
  def self.kn = raise("x")
end
def s = (p yield)
s { kf }
s { ki }
s { ks }
s { kn }
s { A }
def t(x) = [x.kf, x.ki, x.ks, x.kn]
[String, 3, nil].each { |x| p t(x) }
p((t(A) rescue $!.message))
