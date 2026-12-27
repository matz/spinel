# a super() in a lambda of a define_method body inside a def, the parent asking block_given?
class A; def m = block_given? ? "block" : "none"; end
class B < A
  def self.make
    define_method(:m) { l = -> { super() }; l.call }
  end
  make
end
p B.new.m, B.new.m { 1 }
class C < A
  def self.make
    define_method(:m) { pr = proc { super() }; [pr.call, -> { -> { super() }.call }.call] }
  end
  make
end
p C.new.m, C.new.m { 1 }
