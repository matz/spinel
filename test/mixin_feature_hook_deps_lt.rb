# Overridden `<` on the includer or its superclass keeps `base < self` dynamic
# instead of folding it against the ancestry record.

module GuardMod
  def self.append_features(base)
    return false if base < self
    super
  end
  def guard_hi = :guard_hi
end

class CustomLt
  def self.<(mod) = true
  include GuardMod
end

class CustomLtParent
  def self.<(mod) = true
end

class CustomLtChild < CustomLtParent
  include GuardMod
end

class NormalLt
  include GuardMod
end

p CustomLt.include?(GuardMod), CustomLtChild.include?(GuardMod), NormalLt.include?(GuardMod), NormalLt.new.guard_hi
