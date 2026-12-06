p [1, 2].group_by { |e| [e, "a"][0] }
p (1..2).group_by { |e| [e, "a"][0] }
p({a: 1}.group_by { |k, v| [v, "a"][0] })
p [1.5, 2.5].group_by { |e| [e, "a"][0] }
p [1, 2].group_by { |e| x = [e, "a"][0]; x }

def key(v) = v
key("s") if ARGV.size > 99
p [1, 2].group_by { |e| key(e) }

def key2(v) = v
key2(:s) if ARGV.size > 99
p [1, 2].group_by { |e| key2(e) }

h = {}
[1, 2].each { |e| (h[[e, "a"][0]] ||= []) << e }
p h
