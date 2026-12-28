class K
  def self.method_missing(n, *a) = "s"
  def self.respond_to_missing?(n, p = false) = true
end
p defined?(K.foo.size)
p defined?(K.foo[0])
p defined?(K.foo + "x")
p defined?(K.foo)
