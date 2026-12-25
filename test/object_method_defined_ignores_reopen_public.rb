def top1; end
class Object; public :top1; end
p Object.method_defined?(:top1), Object.public_method_defined?(:top1), Object.private_method_defined?(:top1)
