# A mixin feature hook (append_features, prepend_features) that may write
# its parameter before its super: the super looks at the value when it
# runs. The class or module the mixin was given mixes in as before;
# nothing that is a class raises CRuby's TypeError.
class Target; end
class Other; end

module Kept
  def self.append_features(base)
    base = Other if ARGV.size > 99
    super
  end
  def tag = :kept
end
Target.include(Kept)
p Target.new.tag
p Other.new.respond_to?(:tag)

module Pre
  def self.prepend_features(base)
    base = base
    base = false if ARGV.size > 99
    super
  end
  def tag3 = :pre
end
class Target
  prepend Pre
end
p Target.new.tag3

module ToInt
  def self.append_features(base)
    base = 1 if ARGV.size < 99
    super
  end
end
begin
  class Target
    include ToInt
  end
rescue TypeError => e
  p e.class, e.message
end

module ToNil
  def self.append_features(base)
    base = nil unless ARGV.size > 99
    super
  end
  def tag4 = :nil
end
begin
  class Other
    include ToNil
  end
rescue TypeError => e
  p e.message
end
p Other.new.respond_to?(:tag4)
