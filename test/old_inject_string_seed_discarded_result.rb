s = +"a"
[1, 2].inject(s) { |z, i| z << "r" }
p s
