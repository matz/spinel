# A module's own append_features runs at an include while another class
# of the program defines an instance method named include.
module Own
  def self.append_features(base)
    puts "own #{base}"
  end
  def hi = 1
end
class Target
  include Own
end
class Other
  def include(m) = "other #{m}"
end
p Target.include?(Own)
p Target.new.respond_to?(:hi)

class Target2
end
Target2.include(Own)
p Target2.include?(Own)

module WithSuper
  def self.append_features(base)
    puts "with super #{base}"
    super
  end
  def ho = 2
end
class Target3
  include WithSuper
end
p Target3.new.ho
p Other.new.include(1)
