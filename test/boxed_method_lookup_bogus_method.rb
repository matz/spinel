x = [nil, 1].first
p (x.method(:zz) rescue [$!.class, $!.message])
y = [nil, "s"].last
p (y.method(:zz) rescue [$!.class, $!.message])
