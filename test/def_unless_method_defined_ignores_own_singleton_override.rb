class K
  def self.method_defined?(n) = true
  def a = 1 unless method_defined?(:a)
  def b = 1 unless K.method_defined?(:b)
end
p K.new.respond_to?(:a), K.new.respond_to?(:b)
