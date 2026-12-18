module FromParent
  def m = 1
end
class Parent
  prepend FromParent unless ARGV.empty?
end
class Child < Parent
  def self.cut
    undef_method :m
  end
end
begin
  Child.cut
  p :ok
rescue NameError => e
  p e.name
end
module M
  def f = 1
end
class C
  include M
  prepend M unless ARGV.empty?
  def self.cut
    undef_method :f
  end
end
C.cut
p :ok
