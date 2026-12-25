# spinel: int64
S = Struct.new(:v)
S.new(2**70)
m = S.new([1].index(7)).v
def t; p yield; rescue NoMethodError => e; puts "NoMethodError"; rescue TypeError => e; puts "TypeError"; end
def may(i) = i > 0 ? i : nil
t { m.to_i }
t { m.send(:to_i) }
t { m <=> nil }
t { m & 3 }
t { m | 3 }
t { m ^ 3 }
t { m.eql?(nil) }
t { m === nil }
t { m.respond_to?(:+) }
t { m.respond_to?(:to_a) }
t { m.abs }
t { m.even? }
t { m.bit_length }
t { m.coerce(1) }
t { m.object_id == nil.object_id }
t { m.to_a }
t { m.to_h }
t { m.to_s }
t { m.inspect }
t { m.nil? }
t { m == nil }
t { m == 3 }
t { m.class }
t { m.to_f }
t { !m }
t { m || 2 }
t { m + 1 }
t { m < 1 }
t { m.hash == nil.hash }
t { m.frozen? }
t { m.dup }
t { m.itself }
t { [m].compact }
t { "#{m}|" }
t { m&.succ }
t { m.zero? }
t { m.is_a?(Integer) }
t { m.instance_of?(NilClass) }
s = S.new(2**70 - 2**70 + 3)
t { 3r === s.v }
t { 3.0 === s.v }
def f(x) = x
f(2**70)
t { f([1].index(7)).to_i }
t { f([1].index(7)) & 1 }
