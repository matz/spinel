# A boxed Method remembers the definition on the receiver's arm.
# Pinning the entire call to Object would lose the singleton override.
class LocalVersion
  def self.mark = :own
end
class RootVersion; end
class Object
  def mark = :first
end
k = [RootVersion, String][ARGV.size]
other = [LocalVersion, RootVersion][ARGV.size]
a = k.method(:mark)
b = other.method(:mark)
class Object
  def mark = :second
end
p a.call, b.call, k.method(:mark).call
