# a subclass of Fiber
class F < Fiber
  attr_reader :tag
  def initialize(tag, &b)
    @tag = tag
    super(&b)
  end
end
f = F.new(:x) { |a| b = Fiber.yield(a + 1); b * 2 }
p f.class, f.tag, f.is_a?(Fiber), f.resume(1), f.resume(5), f.alive?
class G < Fiber; end
g = G.new { Fiber.current.class }
p g.resume, G.superclass
class F2 < Fiber; attr_accessor :v; def hi = resume(1); end
f = F2.new { |a| Fiber.current.v = a; Fiber.current.equal?(f) }
p f.hi, f.v, f.alive?
p F2.new {}.is_a?(Fiber), F2 === F2.new {}, F2.instance_methods(false).sort
begin; F2.new; rescue => e; p e.class, e.message; end
class G2 < Fiber; def initialize; end; end
begin; G2.new.resume; rescue => e; p e.class, e.message; end
f = F2.new { raise "x" }
begin; f.resume; rescue => e; p e.message; end
begin; f.resume; rescue => e; p e.class, e.message; end
f = F2.new { Fiber.yield 1; 2 }
f.resume; begin; f.raise ArgumentError, "q"; rescue => e; p e.class, e.message; end
p f.inspect =~ /\A#<F2:0x\h+ .*\(terminated\)>/ ? :ok : f.inspect
class H < Fiber; def resume(*a) = [:r, super]; end
p H.new { |x| x }.resume(3)
begin; F2.new(1) {}; rescue => e; p e.class, e.message; end
begin; F2.new({}) {}; rescue => e; p e.class, e.message; end
h = { f => 1 }; p h[f], f == f, f.hash == f.hash, f.frozen?, f.instance_variables
p F2.yield rescue p $!.class, $!.message
p F2.current.class
begin; F2.allocate.resume; rescue => e; p e.class, e.message; end
