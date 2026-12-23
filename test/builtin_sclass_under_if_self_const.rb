# `self::NAME` in a singleton method of a reopened builtin class whose
# `class << self` stands under an if: the builtin's own constant
# (Float::EPSILON, Integer::MAX is none and raises NameError).
class Float
  if ARGV.empty? then class << self
    def tiny = self::EPSILON < 1
    def eps = self::EPSILON
  end end
end
p Float.tiny
p Float.eps == Float::EPSILON
class Integer
  if ARGV.empty?
    class << self
      def nope = (self::NO_SUCH_K rescue $!.class)
    end
  end
end
p Integer.nope
