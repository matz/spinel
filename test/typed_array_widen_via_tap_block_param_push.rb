i = [1.5]
j = i.dup.freeze
k = i
k.tap { |t| t.push(:z) }
p i
