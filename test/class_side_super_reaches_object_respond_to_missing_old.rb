class Object
  def respond_to_missing?(n, p = false) = n == :everything || super
end
class L
  def self.respond_to_missing?(n, priv = false) = n == :own || super
end
p L.respond_to?(:own), L.respond_to?(:everything), L.respond_to?(:none)
