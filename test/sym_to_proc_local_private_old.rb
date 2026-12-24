class Foo
  def pub = 2
  private def secret = 1
end
s = :secret
r = begin
  [Foo.new].map(&s)
rescue NoMethodError => e
  "NoMethodError"
end
p r
