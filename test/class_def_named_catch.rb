# A class's own catch answers in that class; elsewhere the name is Kernel's.
class A
  def t = catch(:x) { throw :x, 4 }
end

class B < A
  def catch(t) = [:b, t, block_given?]
end

class C
  def self.catch(t) = [:c, t, block_given?]
  def self.t = catch(:x) { 1 }
end

module M
  def catch(t) = [:m, t, yield]
end

class D
  include M
  def t = catch(:x) { 1 }
end

p A.new.t, B.new.t, C.t, D.new.t
p catch(:a) { throw :a, 2 }
p catch { |tag| throw tag, 6 }
