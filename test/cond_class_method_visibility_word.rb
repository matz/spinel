# A visibility word on a class method under a run-time condition changes
# the method's visibility only where it runs.
class A
  def self.m = 1
  private_class_method :m if ARGV.size > 99
end
p A.m
class B
  class << self
    def m = 2
    private :m if ARGV.size > 99
  end
end
p B.m
class C
  def self.m = 3
  private_class_method :m if ARGV.size < 99
end
begin
  p C.m
rescue NoMethodError => e
  p e.message
end
module M
  def self.m = 4
  private_class_method :m if ARGV.size > 99
end
p M.m
class D
  def self.k(x) = x * 2
  private_class_method :k unless ARGV.empty?
  def self.use = k(5)
end
p D.k(3)
p D.use
class F < A
end
p F.m
p A.public_send(:m)
p((C.public_send(:m) rescue $!.class))
p C.send(:m)
