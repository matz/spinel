# An alias under a run-time condition in a top-level `class << R` takes
# effect when its branch runs, aliasing a class method R's body defined.
class R
  def self.make(v) = v
end
class << R
  alias saved make if ARGV.empty?
  alias never make if ARGV.size > 99
end
p R.saved(4)
p R.respond_to?(:never)

class Q
  class << self
    def make(v) = v * 2
  end
end
class << Q
  if ARGV.empty?
    alias saved make
  end
  def make(v) = v + 100
end
p Q.respond_to?(:saved)
p Q.saved(4), Q.make(4)
