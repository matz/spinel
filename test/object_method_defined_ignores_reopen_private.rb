public
def top3; end
class Object; private :top3; end
p Object.method_defined?(:top3), Object.private_method_defined?(:top3)
