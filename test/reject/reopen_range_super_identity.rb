# spinel: reject-unsupported: super in a reopened Range method that answers by identity
class Range; def ==(o) = (puts "eq"; super); end
a = [1..2, 3]
p a[0] == (1..2)
