m = Array.new(2) { [0, 0] }
m.map { |r| r }.each { |r| r[0] = :sym }
p m
