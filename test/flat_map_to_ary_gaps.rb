class BadA; def to_ary = 5; end
begin; p [1].flat_map { |i| BadA.new }; rescue TypeError => e; puts e.message; end
class W; def to_ary = [:w1, :w2]; end
p [1, 2].lazy.flat_map { |i| W.new }.to_a
