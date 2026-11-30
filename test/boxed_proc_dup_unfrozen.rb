# dup of a frozen Proc or lambda held in a boxed slot is an unfrozen copy;
# clone keeps it frozen.
pr = Proc.new { 1 }
pr.freeze
pr = nil if ARGV.size > 99
p pr.dup.frozen?
la = -> { 2 }
la.freeze
la = 7 if ARGV.size > 99
p la.dup.frozen?
p la.dup.call
p la.clone.frozen?
p pr.dup.call
