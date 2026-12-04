# A method's own `&b` forwarded to find or detect in two places (by hand,
# or the arms a splat is spread into): each forward becomes a yield, where
# the second kept the parameter a value that an inlined method has none of.

def pick(t, x, &b) = x ? t.find(&b) : t.detect(&b)
p pick({1 => 2, 3 => 4}, true) { |k, v| v > 2 }
p pick({1 => 2, 3 => 4}, false) { |pair| pair[0] == 1 }
p pick({1 => 2}, true) { |k, v| v > 5 }

def look(t, x = nil, &b) = x ? t.find(x, &b) : t.find(&b)
p look({1 => 2, 3 => 4}) { |k, v| k == 3 }
p look({1 => 2, 3 => 4}, -> { :none }) { |k, v| k == 9 }

def fwd_find(t, *a, &b) = t.find(*a, &b)
p fwd_find({1 => 2, 3 => 4}) { |k, v| v > 2 }
p fwd_find({1 => 2, 3 => 4}, -> { 0 }) { |k, v| false }
p fwd_find({1 => 2}).class

def fwd_detect(t, *a, &b) = t.detect(*a, &b)
p fwd_detect({1 => 2, 3 => 4}) { |k, v| v > 9 }
p fwd_detect({1 => 2, 3 => 4}) { |k, v| v > 3 }
