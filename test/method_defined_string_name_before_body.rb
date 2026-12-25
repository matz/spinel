class K
  def self.setup = (def m = :k)
end
nm = "m"
p K.method_defined?(:m), K.method_defined?(nm)
K.setup
p K.method_defined?(:m), K.method_defined?(nm)
