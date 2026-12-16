a = [1, nil, "s"]
p a.delete(nil) { :absent }
p a.delete(nil) { :absent }
p a
p [1, "s"].find { |v| v = "changed"; true }
b = [1, "s"]
p b.detect { b[0] = 42; true }
p b

a = [1, 2]
p a.each_index { |i| p i; a << 3 if i == 0 }
a = "after"
p a
