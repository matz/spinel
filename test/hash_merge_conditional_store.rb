a = []
h = {"k" => 1}
a[0] ||= h
a[0].merge!({"k" => 2}) { |_, old, value| [old, value] }
p h

b = [true]
k = {"k" => 1}
b[0] &&= k
b[0].merge!({"k" => 2}) { |_, old, value| [old, value] }
p k
