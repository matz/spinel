# Hash#transform_keys and transform_keys! with a mapping, with and without a block
h = { a: 1, b: 2, c: 3 }
p h.transform_keys({ a: :x }), h.transform_keys({ a: :x }) { |k| k.to_s }, h.transform_keys({})
p h.transform_keys({ a: :b, b: :a })
g = { a: 1, b: 2 }
p g.transform_keys!({ a: :b, b: :a }), g
g = { a: 1, c: 2 }
p g.transform_keys!({ a: :x }) { |k| k.to_s }, g.equal?(g)
g = { "a" => 1 }
p g.transform_keys!({ "a" => "z" }), g
p({ a: 1 }.transform_keys!({ b: :c }))
begin; { a: 1 }.transform_keys!(1); rescue TypeError => e; p e.message; end
begin; { a: 1 }.transform_keys(1, 2); rescue ArgumentError => e; p e.message; end
begin; { a: 1 }.freeze.transform_keys!({ a: :b }); rescue FrozenError => e; p e.class; end
p({ a: 1 }.transform_keys!(&:to_s))
