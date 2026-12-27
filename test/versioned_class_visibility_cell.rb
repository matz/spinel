# class methods of two versions under private_class_method or a `class << self` word
def t; p yield; rescue NoMethodError => e; puts e.message; end
class A0
  def self.m = 1
  private_class_method :m if $0
end
t { A0.m }
class B0
  def self.m = 1
  private_class_method :m if $0
  def self.m = 2 if ARGV.any?
end
t { B0.m }
class B1
  def self.k = 1
  private_class_method :k
  def self.k = 2 if ARGV.any?
end
t { B1.k }
class C1
  class << self
    def j = 1
  end
  private_class_method :j if $0
  class << self
    def j = 2 if ARGV.any?
  end
end
t { C1.j }
class A2
  class << self
    def m = 1
    private :m
    def m = 2 if ARGV.any?
    def go = m
  end
end
t { A2.m }
t { A2.go }
class B2
  def self.m(x) = x
  private_class_method :m if $0
  def self.m(x) = 2 if ARGV.any?
end
t { B2.m(1) }
t { B2.send(:m, 1) }
t { B2.method(:m).call(3) }
p B2.respond_to?(:m)
class C2 < B2
  def self.go = m(7)
end
t { C2.m(1) }
t { C2.go }
[A2, B2].each { |k| t { k.public_send(:m) } }
class D2
  def self.m = 1
  if ARGV.any?
    def self.m = 2
    private_class_method :m
  end
end
t { D2.m }
class E
  def self.m = 1
  private_class_method :m
  def self.m = 2 if ARGV.any?
  def self.go = m
end
t { E.go }
t { E.m }
class I
  private def m = 5
  def go = m
end
t { I.new.m }
t { I.new.go }
