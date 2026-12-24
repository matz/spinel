t = Array.new(2) { Array.new(2, 0) }
t.each { |r| r.unshift(1.5) }
p t
