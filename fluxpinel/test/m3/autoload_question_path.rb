# autoload? answers the path in its own String, also for the autoload of a
# superclass or an included module
module M; autoload :Z, "nofeature_of_a_long_name_z"; end
module N; autoload :Y, "nofeature_of_a_long_name_y"; end
class Base; autoload :X, "nofeature_of_a_long_name_x"; end
class Sub < Base; include N; end
20.times do
  r = [M.autoload?(:Z), Sub.autoload?(:X), Sub.autoload?(:Y)]
  p r if r != ["nofeature_of_a_long_name_z", "nofeature_of_a_long_name_x", "nofeature_of_a_long_name_y"]
end
p M.autoload?(:Z), Sub.autoload?(:X), Sub.autoload?(:Y)
