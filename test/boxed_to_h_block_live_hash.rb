# to_h with a block on a boxed Hash walks the Hash itself: a value changed by
# the block is seen, a key it deletes is not met, and one it adds raises.
def try; r = yield; p r; rescue => e; puts "#{e.class}: #{e.message}"; end
h = { a: 1, b: 2 }
x = [h, 1][ARGV.size]
try { x.to_h { |k, v| h[:c] = 1; [k, v] } }
try { r = x.to_h { |k, v| break :x if ARGV.include?("s"); h[:c] = 1; [k, v] }; r }
try { x.to_h { |k, v| h[:b] = 9; [k, v] } }
h[:b] = 2
try { r = x.to_h { |k, v| break :x if ARGV.include?("s"); h[:b] = 9; [k, v] }; r }
h[:b] = 2
try { x.to_h { |k, v| h.delete(:b); [k, v] } }
h[:b] = 2
try { r = x.to_h { |k, v| break :x if ARGV.include?("s"); h.delete(:b); [k, v] }; r }
h[:z] = 5
p h
s = { "x" => 1, "y" => 2 }
t = [s, 1][ARGV.size]
try { t.to_h { |k, v| s["y"] = 5; [k + "!", v] } }
try { t.to_h { |k| [k, 0] } }
try { t.to_h { |k, v| k } }
try { t.to_h { |k, v| [k] } }
try { t.to_h { |k, v| s["z"] = 5; [k, v] } }
