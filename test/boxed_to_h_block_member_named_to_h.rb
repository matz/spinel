# A Struct or Data member named to_h answers for the method, also on a boxed
# receiver called with a block, which does not run.
S = Struct.new(:to_h)
D = Data.define(:to_h)
T = Struct.new(:a)
class U < Struct.new(:to_h); end
class Own; def to_h = { own: yield }; end
[S.new(7), D.new(to_h: 8), U.new(9), T.new(3), Own.new].each { |x| p x.to_h { |k, v| [k, v] } }
[S.new(7), T.new(3)].each { |x| r = x.to_h { |k, v| break :x if ARGV.include?("s"); [k, v] }; p r }
pr = proc { |k, v| [k, v] }
[S.new(7), D.new(to_h: 8), T.new(3)].each { |x| p x.to_h(&pr) }
