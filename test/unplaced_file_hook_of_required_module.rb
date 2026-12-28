# `include Reqs` in a file with no place in the load order (a require of a computed path may load any file first), of a
# module another file defines, which that file requires at its head: the module is there whoever loads the file, and its
# `included` hook runs where the include stands. `base.extend(ClassMethods)` of the hook was refused.
ARGV.each { |a| require a }
require_relative "unplaced_file_hook_of_required_module/v"
require_relative "unplaced_file_hook_of_required_module/a"

class W < V
  req a: 1
end

p V.reqs, W.reqs, W.new.b(0)

# a class whose file requires, below it, one that reopens it; two modules' files at the head, a prepended hook
p A1.new.hi, A1.cm, A1.kids, B1.cm, A1.superclass
p B1.new.z, B1.pm, B1.ancestors.first(3)
