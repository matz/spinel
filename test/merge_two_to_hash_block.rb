class E; def to_hash; {7 => 8}; end; end
class F; def to_hash; {7 => 9}; end; end
p({1=>2}.merge(E.new, F.new) { |k, o, n| o + n })
