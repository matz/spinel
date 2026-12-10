# A visibility word in a reopening of the class, after the def: the
# reflection reads placed between the def and the word answer as CRuby
# does there, and those after it with the word applied.
# (the lists are sorted: the order of a class table's names is CRuby's hash order)
class C
  def a = 1
  def b = 2
end
class D < C
  def d = 4
end
module M
  def m = 5
end
class E
  include M
end

def show
  p C.instance_methods(false).sort, C.public_instance_methods(false).sort
  p C.private_instance_methods(false), C.protected_instance_methods(false)
  p C.method_defined?(:a), C.public_method_defined?(:a)
  p C.private_method_defined?(:a), C.protected_method_defined?(:a)
  p D.public_method_defined?(:a), D.private_method_defined?(:a), D.instance_methods.include?(:a)
  p C.new.respond_to?(:a), D.new.respond_to?(:a), C.new.public_methods(false).sort
  p M.instance_methods, M.private_instance_methods(false), E.public_method_defined?(:m)
end

puts "-- defined"
p C.instance_methods(false).sort, C.public_instance_methods(false).sort
p C.private_instance_methods(false), C.protected_instance_methods(false)
p C.method_defined?(:a), C.public_method_defined?(:a)
p C.private_method_defined?(:a), C.protected_method_defined?(:a)
p D.public_method_defined?(:a), D.private_method_defined?(:a), D.instance_methods.include?(:a)
p C.new.respond_to?(:a), D.new.respond_to?(:a), C.new.public_methods(false).sort
p M.instance_methods, M.private_instance_methods(false), E.public_method_defined?(:m)

class C
  private :a
end
module M
  private :m
end
puts "-- private"
p C.instance_methods(false).sort, C.public_instance_methods(false).sort
p C.private_instance_methods(false), C.protected_instance_methods(false)
p C.method_defined?(:a), C.public_method_defined?(:a)
p C.private_method_defined?(:a), C.protected_method_defined?(:a)
p D.public_method_defined?(:a), D.private_method_defined?(:a), D.instance_methods.include?(:a)
p C.new.respond_to?(:a), D.new.respond_to?(:a), C.new.public_methods(false).sort
p M.instance_methods, M.private_instance_methods(false), E.public_method_defined?(:m)

class C
  protected :a
end
puts "-- protected"
p C.instance_methods(false).sort, C.public_instance_methods(false).sort
p C.private_instance_methods(false), C.protected_instance_methods(false)
p C.method_defined?(:a), C.public_method_defined?(:a)
p C.private_method_defined?(:a), C.protected_method_defined?(:a)
p C.new.respond_to?(:a), C.new.public_methods(false).sort

class C
  public :a
end
module M
  public :m
end
puts "-- public"
show
