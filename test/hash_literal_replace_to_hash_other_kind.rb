# Hash#replace takes an object's #to_hash pairs. Where the receiver is a
# literal and to_hash answers another kind of Hash (String keys for a
# Symbol-keyed literal), the call raised TypeError ("can't store String as
# a key in a Hash of Symbol keys") instead of replacing.
class StrKeys; def to_hash = {"b" => 2}; end
class SymKeys; def to_hash = {a: 5}; end
class IntKeys; def to_hash = {1 => "one"}; end
p({a: 1}.replace(StrKeys.new), {a: 1}.replace(SymKeys.new), {"x" => 1}.replace(IntKeys.new))
r = {a: 1}.replace(StrKeys.new)
r["c"] = 3
p r, r.size
p(({a: 1}.freeze.replace(StrKeys.new) rescue $!.class))
