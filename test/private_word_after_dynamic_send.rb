class K
  def a = :a
  def self.setup(n)
    send(n)
    private :a
  end
  def self.mk
    define_method(:zq) { 2 }
    nil
  end
  def self.noop = nil
end
k = K.new
p [k.respond_to?(:a), k.respond_to?(:zq)]
K.setup(:noop)
p [k.respond_to?(:a), k.respond_to?(:zq), (k.a rescue :priv)]
