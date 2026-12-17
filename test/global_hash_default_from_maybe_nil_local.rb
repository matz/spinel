# A global or a constant given a Hash.new with a default through a local that a later write of nil under a
# condition that does not hold may also hold nil keeps the default: a missing key answers it.
h = Hash.new(0)
$g = h
p $g[:missing], $g
$g[:a] += 2
p $g, h
h = nil if ARGV.size > 99
k = Hash.new(5)
k = nil if ARGV.empty?
$k = k
p $k
k2 = Hash.new(7)
$k2 ||= k2
p $k2[:z]
k2 = nil unless ARGV.empty?
h3 = Hash.new { |hh, kk| hh[kk] = kk.to_s * 2 }
$h3 = h3
p $h3[:ab], $h3
h3 = nil if ARGV.size > 99
h4 = Hash.new(0)
X = h4
p X[:missing], X
h4 = nil if ARGV.size > 99
