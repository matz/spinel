# A class's own respond_to_missing? (`def self.`) under a condition only
# the run time decides answers its respond_to? once its branch has run;
# an object's, beside a name the run gives.
$unset = ENV["SPINEL_TEST_UNSET_VARIABLE"]
class S
  if $unset
    def self.respond_to_missing?(name, include_private) = name == :ss
  end
end
p S.respond_to?(:ss)
class T
  def self.respond_to_missing?(name, include_private) = name == :tt unless $unset
end
p T.respond_to?(:tt), T.respond_to?(:uu)
class O
  if $unset
    def respond_to_missing?(name, include_private) = name == :oo
  end
end
names = [:oo, :respond_to_missing?]
p names.map { |n| O.new.respond_to?(n) }, names.map { |n| O.new.respond_to?(n, true) }
