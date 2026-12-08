# spinel: reject-subclass: a def of to_ary in a reopened builtin class (String) under a condition only the run time decides is not supported
# A to_ary added to a builtin class under a condition the run decides was
# not called by a block's implicit destructuring (`|x, y|` answered
# [nil, nil] where CRuby, the branch having run, answers [2, 2]): refused.
unless ARGV.any?
  class String
    def to_ary = [self, 2]
  end
end
p(["", "ab"].map { |x, y| y })
