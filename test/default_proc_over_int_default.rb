h = Hash.new(9)
h.default_proc = proc { |_, k| k + 1 }
puts h[1]
puts h.default.inspect
h[:z] = 1
puts h[2]
