# A method defined by a method no call reaches reads its parameter: the parameter holds a value of any class
class N
  def go(a, b) = 1
end
class M < N
  define_method(:go) { |a| super(a, a); @y = 1 }
end
class K
  def self.f(q) = define_method(:go) { |v| @a = q; @v = v }
  f 1
end
p M.new.tap { |m| m.go(1) }.instance_variables, K.new.tap { |m| m.go(2) }.instance_variables
