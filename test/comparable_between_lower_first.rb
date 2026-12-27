# Comparable#between? looks at the upper bound only where the lower one passes.
def try
  p yield
rescue ArgumentError => e
  puts e.message
end

try { 5.between?(6, :bad) }
try { 5.between?(6, "s") }
try { 5.5.between?(6, nil) }
try { (10**20).between?(10**21, [1]) }
try { 3r.between?(4, :bad) }
try { 5.between?((puts("low"); 6), (puts("high"); :bad)) }
try { 5.between?(1, :bad) }
try { 5.between?(:bad, 9) }
try { 5.between?(5, 5) }
try { 5.between?(1, 4) }
try { 5.between?(2r, 9) }

def num(i) = i > 0 ? 5 : nil
n = num(1)
p n.between?(2r, 9), n.between?(9, 2r), n <=> 2r
