# A builtin class reopened where it may not run (under a condition, in a block) includes a program module: the class
# has the module, its methods and its ancestry only once the reopening ran.
module Sh; def shout = upcase + "!"; end
module Tw; def twice = self * 2; end
module Ar; def second = self[1]; end
def try_s(s) = (s.shout rescue $!.class)
p try_s("x")
if ARGV.empty?
  class String; include Sh; end
end
unless ARGV.size > 1
  class Integer; include Tw; end
end
[1].each { class Array; include Ar; end } if ARGV.empty?
p try_s("y"), (3.twice rescue $!.class), ([4, 5].second rescue $!.class)
p String.include?(Sh), Integer.include?(Tw), Array.include?(Ar)
p 3.is_a?(Tw), [1].is_a?(Ar), "a".kind_of?(Sh)
p String.ancestors.take(3), Integer.ancestors.include?(Tw)
p "q".respond_to?(:shout), 2.respond_to?(:twice), [].respond_to?(:second)
module Neg; def neg_name = "neg"; end
if ARGV.size > 5
  class String; include Neg; end
  class Integer; include Neg; end
end
p String.include?(Neg), Integer.include?(Neg), "a".is_a?(Neg), 1.kind_of?(Neg), String.ancestors.include?(Neg)
p "a".respond_to?(:neg_name), ("a".neg_name rescue $!.class), (1.neg_name rescue $!.class)
