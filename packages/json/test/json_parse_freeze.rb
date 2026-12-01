# JSON.parse(..., freeze: true): every Hash and Array frozen, every String
# (keys too) the interned copy, as json's parser builds them; on_load sees
# the frozen value.
require "json"

p JSON.parse("{}", freeze: true).frozen?
p JSON.parse("[]", freeze: true).frozen?
p JSON.parse('"foo"', freeze: true).frozen?
p JSON.parse('"foo"', freeze: true).equal?(-"foo")
p JSON.parse('{"foo": 1}', freeze: true).keys.first.equal?(-"foo")
a = JSON.parse('["a", {"b": ["c", 1.5, null]}]', freeze: true)
p a
p [a.frozen?, a[0].frozen?, a[1].frozen?, a[1]["b"].frozen?, a[1]["b"][0].frozen?]
p JSON.parse("[1]").frozen?
p JSON.parse('["x"]', freeze: false)[0].frozen?
s = JSON.parse('{"k": "v"}', symbolize_names: true, freeze: true)
p s, s.frozen?, s[:k].frozen?
seen = []
r = JSON.parse('{"a": ["b"]}', freeze: true, on_load: proc { |x| seen << [x, x.frozen?]; x })
p seen
p r.frozen?
