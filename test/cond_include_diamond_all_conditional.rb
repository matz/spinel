# A diamond of modules whose includes all sit under run-time conditions: the
# guard of a module at the bottom, in each module above it, asks the guards
# of the level below once each, however many ways reach them.
module Leaf; end
module Other; end
module CA0; include Leaf if ARGV.size == 0; end
module CB0; include Other if ARGV.size > 5; end
module CA1; include CA0 if ARGV.size < 3; include CB0 if ARGV.size < 4; end
module CB1; include CA0 if ARGV.size < 2; include CB0 if ARGV.size < 5; end
module CA2; include CA1 if ARGV.size < 3; include CB1 if ARGV.size < 4; end
module CB2; include CA1 if ARGV.size < 2; include CB1 if ARGV.size < 5; end
module CA3; include CA2 if ARGV.size < 3; include CB2 if ARGV.size < 4; end
module CB3; include CA2 if ARGV.size < 2; include CB2 if ARGV.size < 5; end
module CA4; include CA3 if ARGV.size < 3; include CB3 if ARGV.size < 4; end
module CB4; include CA3 if ARGV.size < 2; include CB3 if ARGV.size < 5; end
module CA5; include CA4 if ARGV.size < 3; include CB4 if ARGV.size < 4; end
module CB5; include CA4 if ARGV.size < 2; include CB4 if ARGV.size < 5; end
module CA6; include CA5 if ARGV.size < 3; include CB5 if ARGV.size < 4; end
module CB6; include CA5 if ARGV.size < 2; include CB5 if ARGV.size < 5; end
class CTop; include CA6 if ARGV.size < 6; end
p CTop.include?(Leaf), CTop.include?(Other), CTop.new.is_a?(Leaf), CTop.ancestors.size, CB6 <= Leaf, CB6 <= Other
p CA3.ancestors.size, CB2.include?(Leaf), CA1.include?(Other), CTop.ancestors.first(4)
