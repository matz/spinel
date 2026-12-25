class Foo3
  def self.run(n)
    return unless n
    def self.hello = :h
  end
end
Foo3.run(nil)
p Foo3.respond_to?(:hello)
class Foo4
  def self.setup(a)
    raise ArgumentError, "bad" if a.nil?
    def self.out = :out
  end
end
(Foo4.setup(nil) rescue nil)
p Foo4.respond_to?(:out)
class Foo2
  def self.install = yield
  p instance_methods(false)
  install { def late = 1 }
  p instance_methods(false)
end
