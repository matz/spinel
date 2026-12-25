# a boxed upto, downto or step gives the block what the method it runs yields, for each shape of parameters
class Object; def downto(*a) = (yield 1, 2); def upto(*a) = (yield [1, 2]); def step(*a) = [yield(1, 2, 3)]; end
def v(x) = x
v(:s); v(nil)
[2, :s, 2.0].each do |r|
  begin; p(v(r).downto(1) { |a, b| p [a, b] }); rescue => e; puts e.class; end
  begin; p(v(r).downto(1) { |a, b = 9| p [a, b] }); rescue => e; puts e.class; end
  begin; p(v(r).downto(1) { |a, k: 1| p [a, k] }); rescue => e; puts e.class; end
  begin; p(v(r).upto(3) { |a, b| p [a, b] }); rescue => e; puts e.class; end
  begin; p(v(r).upto(3) { |a, *b| p [a, b] }); rescue => e; puts e.class; end
  begin; p(v(r).upto(3) { |*b| p b }); rescue => e; puts e.class; end
  begin; p(v(r).upto(3) { p [_1, _2] }); rescue => e; puts e.class; end
  begin; p(v(r).upto(3) { |a| p a + a }); rescue => e; puts e.class; end
  begin; p(v(r).step(3) { |a, b| p [a, b] }); rescue => e; puts e.class; end
  begin; p(v(r).step(3) { |a, *b| p [a, b] }); rescue => e; puts e.class; end
end
