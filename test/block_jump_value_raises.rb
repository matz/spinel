# A call to a method no class has, as the last value of a block or as the value of a next or a break, beside values of
# one type: the block answers the typed values, and the call raises when it runs.
class Holder
  attr_accessor :x
end
o = Holder.new
o.x = ARGV.empty? ? 5 : 6

def try
  p yield
rescue NameError => e
  p e.class
end

# the block's last value
try { [1, 2].map { |i| next 4 unless o.x.respond_to?(:foo); o.x.foo } }
try { [1, 2].map { |i| next 4.5 unless o.x.respond_to?(:foo); (p 0; o.x.foo) } }
try { [1, 2].map { |i| next 4 if i == 1; o.x.foo } }
try { [1, 2].map { |i| break 4 unless o.x.respond_to?(:foo); o.x.foo } }
try { [1, 2].inject(0) { |a, i| next a + i unless o.x.respond_to?(:foo); o.x.foo } }
try { [1, 2].inject(0) { |a, i| next a + i if i == 1; o.x.foo } }
try { o.instance_eval { next 4 unless x.respond_to?(:foo); x.foo } }
try { o.instance_exec(3) { |k| next k unless x.respond_to?(:foo); x.foo(k) } }

# the value of a next
try { [1, 2].count { |q| next (p(0); o.x.foo) if o.x.is_a?(String); true } }
try { [1, 2].count { |q| next (p(0); o.x.foo) if q == 2; true } }
try { [1, 2].map { |q| next ((o.x.foo)) if q == 2; q } }
try { [1, 2].inject { |a, i| next (p(0); o.x.foo) if o.x.is_a?(String); a + i } }
try { o.instance_eval { next (p(0); x.foo) if x.is_a?(String); x } }

# the value of a break
try { o.instance_eval { break (p(0); x.foo) if x.is_a?(String); 5 } }
try { o.instance_eval { break (p(0); x.foo) if x == 5; 5 } }

# inject with a start value: a `next` value of another kind beside the call is kept as it is
p [1, 2].inject(1) { |a, i| next 2.5 unless i > 9; o.x.foo }
p [1, 2].inject(1) { |a, i| next a + 0.5 unless i > 9; o.x.foo }
p [1, 2].inject(1.5) { |a, i| next 2 unless i > 9; o.x.foo }
p [1, 2].inject(1) { |a, i| next "s" unless i > 9; o.x.foo }
p [1, 2].inject(:s) { |a, i| next "q" unless i > 9; o.x.foo }
p (1..2).inject(1) { |a, i| next a + i unless i > 9; o.x.foo }

# a start value that is no number, beside a `next` of another kind: the last value raises, or is the accumulator
p [1, 2].inject(:s) { |a, i| next 4 unless i > 9; raise(KeyError, "k") }
p [1, 2].inject(true) { |a, i| next "q" unless i > 9; raise "x" }
p [1, 2].inject("s") { |a, i| next :q unless i > 9; raise "x" }
p [1, 2].inject(true) { |a, i| next [1] if i == 1; a }
p [1, 2].inject(1..2) { |a, i| next 2**70 if i == 2; a }
p [1, 2].inject("s") { |a, i| next a + "t" if i == 1; a }
p [1, 2].inject(Time.at(0)) { |a, i| next nil if i == 2; a }
begin
  [1, 20].inject(:s) { |a, i| next 4 unless i > 9; raise a.to_s }
rescue => e
  p e.message
end
