# Autoloads whose files name each other's constants. B is registered ahead
# of A, whose class it is under, and A's file names B where it does not
# run: A loads first. P and Q need neither, and load in the order they
# were registered.
module AmnLib
  autoload :B, File.expand_path("autoload_mutual_names/b", __dir__)
  autoload :C, File.expand_path("autoload_mutual_names/c", __dir__)
  autoload :A, File.expand_path("autoload_mutual_names/a", __dir__)
  autoload :P, File.expand_path("autoload_mutual_names/p", __dir__)
  autoload :Q, File.expand_path("autoload_mutual_names/q", __dir__)
end
puts AmnLib.const_get(ARGV[0] || "A").peer
p AmnLib::C.superclass, AmnLib::B.superclass
p AmnLib::P.name
p AmnLib::Q.peer
p $order
