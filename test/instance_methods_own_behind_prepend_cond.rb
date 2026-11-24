# A class's own method list keeps the class's own def behind a prepend of a
# module whose def of the name stands behind a condition in its body, the
# condition false or true.
module L1; z = ARGV.size > 3 && (def m = 1); end
module L2; z = ARGV.empty? && (def m = 1); end
class K1; prepend L1; def m = 0; end
class K2; prepend L2; def m = 0; end
p K1.instance_methods(false).sort, K1.new.m, K1.public_instance_methods(false).sort
p K2.instance_methods(false).sort, K2.new.m, K2.public_instance_methods(false).sort
p K1.method_defined?(:m), K2.instance_method(:m).owner
