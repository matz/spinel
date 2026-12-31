# clone(freeze:) of a boxed object whose class defines clone, of an exception, and of self with no receiver written.
class A
  attr_reader :log
  def initialize = @log = []
  def clone(freeze: nil)
    c = super
    c.log << :cloned unless c.frozen?
    @log << freeze
    c
  end
end
class B
  def clone(freeze: nil) = [:b, freeze]
end
class C
  def initialize_clone(o, freeze: nil) = (super; p [:hook, freeze])
end
class Er < StandardError
  def initialize_clone(o, freeze: nil) = (super; p [:exhook, freeze])
end
a = A.new
xs = [a, B.new, "s", C.new, Er.new("q")]
xs.each { |x| y = x.clone(freeze: true); p y.frozen?, y.class }
xs.each { |x| y = x.clone(freeze: false); p y.frozen?, y.class }
xs.each { |x| y = x.clone(freeze: nil); p y.frozen?, y.class }
xs.each { |x| y = x.clone; p y.frozen?, y.class }
p a.log
p C.new.clone(freeze: nil).frozen?, a.clone(freeze: nil).frozen?
p Er.new("z").clone(freeze: true).frozen?
e = RuntimeError.new("m")
p e.clone(freeze: true).frozen?
f = [true, false]
f.each { |z| p e.clone(freeze: z).message }
p e.freeze.clone(freeze: false).frozen?
class Ex < StandardError; end
e2 = Ex.new("m")
p e2.clone(freeze: true).frozen?
p e2.clone(freeze: false).frozen?
class K2
  attr_reader :v
  def initialize(v) = @v = v
  def cl(f) = clone(freeze: f)
  def cs(f) = self.clone(freeze: f)
end
k2 = K2.new([3])
p k2.cl(true).frozen?, k2.cs(nil).frozen?
