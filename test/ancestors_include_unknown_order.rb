# A superclass's include in a file that a method body requires has no known
# order against the subclass's include, so the subclass's include is listed,
# as CRuby lists it once the file has loaded.
module UM; end
class UA; end
class UB < UA
  include UM
end
def load_ext
  require_relative 'fixtures/ancestors_unknown_order/ext'
end
load_ext
p UB.ancestors.take(4)
p UB.included_modules.take(2)

# a module included later, from such a file, into a module the superclass
# includes: the class's own include is listed ahead of the superclass
module VM; end
module VN; end
class VA; include VN; end
class VB < VA; include VM; end
def load_ext2
  require_relative 'fixtures/ancestors_unknown_order/ext2'
end
load_ext2
p VB.ancestors.take(5)
