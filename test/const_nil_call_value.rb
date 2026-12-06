# A constant assigned a value that is nil but not the literal (a call to a
# method that answers nil) runs the value for its effects and reads nil.

def none = nil
def noted(n) = (puts "noted #{n}"; nil)

C1 = puts("x")
p C1
C2 = none
p C2

module M
  X = noted(1)
  def self.x = X
end
p M.x

module M2; end
M2::Y = noted(2)
p M2::Y

class K
  LIM = noted(3)
  def self.lim = LIM
  def lim = LIM
end
p K.lim, K.new.lim, K::LIM

# through a receiver held while the value runs, nil or not the literal
def m2 = M2
m2::Z = none
p M2::Z
m2::V = nil
p M2::V

module N
  Z = none
  W = Z
end
p N::W

C3 = (noted(4) if true)
p C3
C4 = noted(5)
p C4.nil?, C4.inspect
