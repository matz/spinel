# A top-level def is a private method of Object's own: every class below Object
# answers private_method_defined? true of it, inherited (and false with
# inherit false), a module and a BasicObject subclass false; a class held in a
# variable too.
def top_def = 1
class C; def x = 1; end
module M; end
p C.private_method_defined?(:top_def), C.method_defined?(:top_def), C.public_method_defined?(:top_def)
p C.private_method_defined?(:top_def, false), C.private_method_defined?(:top_def, true)
p Object.private_method_defined?(:top_def), Object.private_method_defined?(:top_def, false)
p M.private_method_defined?(:top_def), Integer.private_method_defined?(:top_def), String.private_method_defined?(:top_def)
k = [C, Object][rand(1)]
p k.private_method_defined?(:top_def)
p C.private_instance_methods.include?(:top_def), C.private_instance_methods(false).include?(:top_def)
p C.new.respond_to?(:top_def, true)
def pub_one = 2
public :pub_one
class Blank < BasicObject; end
class Sub < Array; end
module M; end
P = Struct.new(:x)
class C; end
p Blank.private_method_defined?(:top_def), Sub.private_method_defined?(:top_def), P.private_method_defined?(:top_def)
p C.public_method_defined?(:pub_one), C.private_method_defined?(:pub_one), C.method_defined?(:pub_one)
p Comparable.private_method_defined?(:top_def), Kernel.private_method_defined?(:top_def), Hash.private_method_defined?(:top_def)
ks = [C, M, Blank, Sub, Integer]
ks.each { |k| p [k.private_method_defined?(:top_def), k.public_method_defined?(:pub_one)] }
p C.private_method_defined?(:top_def, false), Object.private_method_defined?(:top_def, false)
