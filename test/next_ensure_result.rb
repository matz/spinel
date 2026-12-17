# A bare next replaces the pending value in each kind of block result slot.
p Array.new(3) { |i| begin; next 42 if i < 2; 99; ensure; next if i == 0; end }
p Array.new(3) { |i| begin; next "foo" if i < 2; "bar"; ensure; next if i == 0; end }
p [0, 1, 2].map { |i| begin; next "foo" if i < 2; "bar"; ensure; next if i == 0; end }
