# A module that Object includes is listed once for a reopened Array that
# includes the module after Object does, as CRuby skips the include.
module RM; end
module RN; end
class Object; include RM; end
class Array; include RM; end
class Hash; include RN; end
class Object; include RN; end
p Array.ancestors.take(5)
p Hash.ancestors.take(6)
