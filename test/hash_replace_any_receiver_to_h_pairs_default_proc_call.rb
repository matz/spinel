# Hash#replace on a receiver that is no variable (a literal, a method's
# answer) with a Hash of another variant, or with a value that is no Hash,
# was staged NoMethodError: a variable's slot widens to take the other's
# entries, and such a receiver has no slot. The entries, default and
# default proc now move into the receiver as it is, a literal is read as
# the general hash first, and a value that is no Hash is CRuby's
# TypeError.
#
# Hash#default_proc's Proc called with fewer than two arguments answered
# nil without running the block; CRuby's proc call gives the block a nil
# key.
#
# Hash#to_h with a block (a Range's and an Enumerator's too) refused a
# pair that is no pair with Array#to_h's words, which name the element's
# index; Enumerable#to_h's name none and say nil as itself.
def t; yield; rescue => e; "#{e.class}: #{e.message}"; end
def frozen_hash; h = { 1 => 2, 3 => 4 }; h.freeze; h; end
def empty_frozen_hash; h = {}; h.freeze; h; end
def sym_hash; { a: 1 }; end

p t { { a: 1 }.replace(Hash.new(1)) }, t { { a: 1 }.replace(Hash.new(1)).default }
pr = proc { |h, k| h[k] = [] }
p t { { a: 1 }.replace(Hash.new(&pr)).default_proc == pr }, t { { a: 1 }.replace(Hash.new(&pr))[:x] }
p t { frozen_hash.replace(empty_frozen_hash) }, t { { a: 1 }.replace([1]) }, t { { a: 1 }.replace(nil) }
p t { { "a" => 1 }.replace({ b: 2 }) }, t { { a: 1 }.replace({ "b" => 2.5 }) }, t { { a: 1 }.replace({ b: 2 }) }
p t { sym_hash.replace(Hash.new(3)) }, t { sym_hash.replace(Hash.new(3)).default }, t { sym_hash.replace(7) }
p t { h = { a: 1 }; h.replace(Hash.new(5)); [h, h.default] }

p t { Hash.new.default_proc }, t { Hash.new { |hh, k| "k=#{k}" }.default_proc.call(7) }
p t { Hash.new { |hh, k| "k=#{k}" }.default_proc.call }, t { Hash.new { |hh, k| "k=#{k.inspect}" }.default_proc.call(5, 6) }
p t { Hash.new { |hh, k| hh[k] = k.to_s * 2 }.default_proc.call({}, :ab) }

p t { { a: 1, b: 2 }.to_h { |k, v| [k.to_s, v * v, 1] } }, t { { a: 1, b: 2 }.to_h { |k, v| [k] } }
p t { { a: 1 }.to_h { |k, v| k } }, t { { a: 1 }.to_h { |k, v| nil } }, t { { a: 1 }.to_h { |k, v| [v, k] } }
p t { (1..2).to_h { |x| [x, x, x] } }, t { (1..2).to_h { |x| x } }, t { [1].each.to_h { |x| x } }
p t { [1, 2].to_h { |x| [x, x, x] } }, t { [1].to_h { |x| x } }, t { [[1, 2, 3]].to_h }, t { [[1, 2]].to_h { |a, b| [b, a] } }

# A program's own each that answers the Array keeps Array#to_h's words.
class Items; def each = [1]; end
p t { Items.new.each.to_h { |x| x } }
# A frozen receiver raises before the argument's to_hash runs.
tho = Object.new; def tho.to_hash; puts "to_hash ran"; { a: 3 }; end
p t { frozen_hash.replace(tho) }
