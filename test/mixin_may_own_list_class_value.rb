# A class's own method list, read on a class held in a value, leaves out a
# mixin that may not have run: the mixin's copies are the module's methods,
# never the class's own
module M; def hi = :m; end
class KA; def own = 1; end
class KB; def other = 2; end
class KC; def third = 3; end
begin
  z = [raise("x"), (class KA; include M; end; 0)]
rescue
end
class KC; include M if ARGV.empty?; end
p KA.instance_methods.include?(:hi), KC.instance_methods.include?(:hi)
p [KA, KB, KC].map { |c| c.instance_methods(false).sort }
p [KA, KB, KC].map { |c| c.public_instance_methods(false).sort }
p [KA, KC].map { |c| [c.method_defined?(:hi), c.method_defined?(:own)] }
p z
