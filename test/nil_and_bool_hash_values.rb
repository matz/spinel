# nil, false, true and 0 each hash apart, as they are not eql?.
t = [1].empty?
p t.hash == nil.hash, false.hash == nil.hash, true.hash == nil.hash
p false.hash == true.hash, false.hash == 0.hash, nil.hash == 0.hash
p nil.hash == [nil].first.hash, false.hash == t.hash, [nil].hash == [false].hash
p [nil, false].hash == [nil, false].hash
h = { false => 1, nil => 2, 0 => 3 }
p h[false], h[nil], h[0], h[t]
p [nil, false, 0, nil, false].uniq
