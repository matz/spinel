# A `class << self` accessor called on a class known only at run time takes a
# splat, whose count is told as it runs: an empty one reads, a writer's one
# value is stored, and any other count is an ArgumentError.
class Base
  class << self
    attr_accessor :list
    attr_reader :name_of
    def plain = :plain
  end
  def read(*a) = self.class.list(*a)
  def named(*a, **k) = self.class.name_of(*a, **k)
  def ask(name, *a) = self.class.send(name, *a)
  def method_missing(name, *args)
    self.class.respond_to?(name) ? self.class.send(name, *args) : super
  end
  def respond_to_missing?(name, all = false) = self.class.respond_to?(name) || super
end
class Sub < Base
  self.list = [1]
  @name_of = "sub"
end
class Other < Base
end
def try
  yield
rescue ArgumentError, NoMethodError => e
  "#{e.class}: #{e.message}"
end
p Sub.new.read, Other.new.read
p try { Sub.new.read(1, 2) }
p Sub.new.named, try { Sub.new.named(a: 1) }
p Sub.new.ask(:list), Sub.new.ask(:name_of), Sub.new.ask(:plain)
p try { Sub.new.ask(:list, 5) }, try { Sub.new.ask(:absent) }
p Sub.new.ask(:list=, [2]), Sub.list, Other.list
p try { Sub.new.ask(:list=) }, try { Sub.new.ask(:list=, 1, 2) }
p Sub.new.list, Sub.new.name_of, Sub.new.plain
p try { Sub.new.list(3) }
ks = [Sub, Other]
ks.each { |k| p k.list(*[]) }
