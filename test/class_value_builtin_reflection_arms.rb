# Reflection on a Class value that may be a builtin class or module answers
# as the builtin's constant does: the instance method lists from CRuby's
# rows, instance_method's NameError for a name the builtin lacks, and the
# class variable questions; held in a block's parameter, an Array's
# element, or a local typed a Class
class Foo
  def hi = 1
  @@v = 3
end
[Foo, String].each { |k| p k.name }
[Foo, Comparable].each { |k| p k.instance_methods(false).sort.first(3) }
[Foo, Integer].each { |k| p k.public_instance_methods(false).include?(:hi) }
[Foo, Integer].each { |k| p k.private_instance_methods(false).include?(:hi) }
[Foo, String].each { |k| p k.instance_methods.include?(:upcase) }
[Foo, String].each { |k| begin; p k.instance_method(:hi).name; rescue NameError => e; p e.message; end }
[Foo, Comparable].each { |k| begin; p k.instance_method(:hi).name; rescue NameError => e; p e.message; end }
[Foo, String].each { |k| p k.class_variable_defined?(:@@v) }
[Foo, String].each { |k| p k.class_variables }
[Foo, String].each { |k| begin; p k.class_variable_get(:@@v); rescue NameError => e; p e.message; end }
p [String, Integer].map { |k| k.instance_methods(false).size > 3 }
[String, Integer, Enumerable].each { |k| p k.instance_methods(false).include?(:upcase) }
[Comparable, Kernel].each { |k| p k.private_instance_methods(false).include?(:puts) }
y = [Hash, Array][rand(1)]
p y.public_instance_methods(false).include?(:each_pair)
begin; y.instance_method(:nope); rescue NameError => e; p e.message; end
x = rand(2) > 5 ? Foo : Float
p x.instance_methods(false).include?(:floor)
p x.instance_methods.include?(:hi)
p x.private_instance_methods(false)
z = rand(2) > 5 ? Comparable : Float
p z.instance_methods(false).include?(:floor)
w = rand(2) > 5 ? Foo : Comparable
p w.public_instance_methods.sort.first(2)
