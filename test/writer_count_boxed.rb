# An attribute's writer sent another count than one raises ArgumentError on a boxed receiver too, once its arguments ran
class A
  attr_accessor :w
  def two = self.send(:w=, 3, 4)
  def none = self.send(:w=)
end
class B < A
  def w=(a, b = 0)
    @w = a + b
  end
end
class D
  attr_accessor :w, :q
end
S = Struct.new(:q)
def try = (yield rescue [$!.class, $!.message])
p try { A.new.two }, try { A.new.none }, try { B.new.two }, try { B.new.none }
[A.new, B.new, D.new, 5].each do |o|
  p try { o.send(:w=, (puts "x"; 1), (puts "y"; 2)) }
  p try { o.send(:w=, 1, k: 1) }
  try { o.send(:w=, 3, 4); puts "taken" }
end
# no class defines the name
[D.new, S.new(1), 5].each { |o| p try { o.send(:q=, 1, 2) }, try { o.public_send(:q=) } }
