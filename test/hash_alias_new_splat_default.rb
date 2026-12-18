Lookup = Hash
$h = Lookup.new(*["missing"])
$h[1] = 2
p $h[0], $h[1]
