require "set"
x = Set.new(1..12)
x.each { |e| x.delete(e) if e > 6 }
p x.size
