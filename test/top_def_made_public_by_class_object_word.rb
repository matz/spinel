def top = 1
class C; end
class Object; public :top; end
p C.public_method_defined?(:top)
p C.instance_methods.include?(:top)
