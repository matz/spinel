# Module#constants lists the constants of a module a body includes or
# prepends where the run decides (`include P if c`, in a block), once the
# mixin has run; one that did not run adds nothing.
module P; PC = 5; end
module Q; QC = 1; end
module R; include Q; RC = 3; end

class B1
  include P if ARGV.empty?
  BC = 2
end
p B1.constants, B1.constants(false)

class B2
  include P unless ARGV.empty?
  BC = 2
end
p B2.constants

class B3
  1.times { prepend P }
  CC = 4
end
class B4 < B3; DC = 1; end
p B3.constants, B4.constants
k = ARGV.empty? ? B4 : B3
p k.constants

class B5
  include R if ARGV.empty?
end
p B5.constants
