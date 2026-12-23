# spinel: reject-subclass: prepend of the builtin module Kernel in code of a class or module body that may not run
# A prepend of Kernel in an iterator's block of a module body (a block that
# may never run): refused, as another builtin module's is.
module Counts
  ARGV.each { prepend Kernel }
end
include Counts
p Counts.ancestors.include?(Kernel)
