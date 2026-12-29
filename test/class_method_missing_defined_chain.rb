class K
  def self.method_missing(n, *a) = "s"
  def self.respond_to_missing?(n, p = false) = n == :foo
end
p defined?(K.foo.size)
