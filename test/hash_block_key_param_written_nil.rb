# A Hash block whose Integer key parameter the block may write nil to:
# the key is bound with room for the nil.
h = { 1 => 2 }
p h.to_h { |k, v| (k = nil) if ARGV.size > 99; [v, k] }
h = { 1 => 2, 3 => 4 }
p h.to_h { |k, v| (k = nil) if v == 4; [v, k] }
p h.map { |k, v| (k = nil) if v == 4; [v, k] }
h.each { |k, v| (k = nil) if v == 4; p [v, k] }
h.each_pair { |k, v| (k = nil) if v == 4; p [v, k] }
p h.count { |k, v| (k = nil) if v == 4; k.nil? }
p h.filter_map { |k, v| (k = nil) if v == 4; [k] }
p h.reject { |k, v| (k = nil) if v == 4; k.nil? }
