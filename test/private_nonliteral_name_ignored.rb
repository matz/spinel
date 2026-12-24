class A
  def m = 1
  def self.hide(n) = private(n)
end
A.hide(:m)
p((A.new.m rescue $!.class))
