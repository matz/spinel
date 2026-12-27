# An inherited class method whose call on self reaches an override that is
# defined again, or taken away, answers what the run's method table holds
# at each call.

class Base
  def self.label; "base"; end
  def self.show(n)
    "#{label}-#{n}"
  end
end

class Again < Base
  def self.label; "first"; end
end
puts Again.show(1)
class Again
  def self.label; "second"; end
end
puts Again.show(2)

class Gone < Base
  def self.label; "gone"; end
end
puts Gone.show(3)
class Gone
  class << self
    remove_method :label
  end
end
puts Gone.show(4)

class Kept < Base
  def self.label; "kept"; end
end
puts Kept.show(5)
puts Base.show(6)
