module Extra
  def append_features(base)
    puts "extra"
  end
end
Object.prepend(Extra)

module Plain
  def tag = :plain
end
class Target
end
Target.include(Plain)
p Target.new.tag

module Own
  def self.append_features(base)
    puts "own"
    super
  end
  def tag = :own
end
Target.include(Own)
p Target.new.tag
