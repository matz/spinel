# A feature hook whose parameter is written with its own value ahead of
# its super (`base = base`) mixes in where it is called from and runs its body
class Target; end
module Own
  def self.append_features(base)
    puts "own"
    base = base
    super
  end
  def tag = :own
end
Target.include(Own)
p Target.new.tag
module Pre
  def self.prepend_features(base)
    puts "pre #{base}"
    base = base
    super
  end
  def tag = [:pre, super]
end
Target.prepend(Pre)
p Target.new.tag
class Other
  include Own
end
p Other.new.tag
