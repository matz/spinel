# A class method of a reopened builtin class, defined under a run-time
# condition, reads the builtin's constant through self.
class Float
  if ARGV.empty? then def self.big?(x) = x >= self::MAX end
  unless ARGV.size > 3
    def self.eps = self::EPSILON
  end
end
p Float.big?(1.0)
p Float.big?(Float::MAX)
p Float.eps == Float::EPSILON
class Integer
  LIMIT = 7
  if ARGV.empty? then def self.lim = self::LIMIT end
end
p Integer.lim
