# A class method inside a Class.new builder block calling define_method
# registers its body form against the builder's class and orders calls and
# respond_to? through version cells.
C = Class.new do
  def self.add_extra
    define_method(:extra) { 42 }
  end
end
c = C.new
p c.respond_to?(:extra)
C.add_extra
p c.respond_to?(:extra), c.extra
