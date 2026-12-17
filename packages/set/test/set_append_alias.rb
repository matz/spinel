# Set#<< is an alias of Set#add, as in CRuby: the two UnboundMethods are equal.
require "set"
p Set.instance_method(:<<) == Set.instance_method(:add)
s = Set[1]
p s << 2, s.method(:<<).arity
