module M; def ===(o) = true; end
class K1; extend M; end
class K2 < K1; def self.===(o) = false; end
def kk(n) = n == 0 ? K1 : K2
[0,1].each { |n| case 1 when kk(n) then puts "k#{n}y" else puts "k#{n}n" end }
[0,1].each { |n| r = (case 1 when kk(n) then :y else :n end); p r }
[0,1].each { |n| p kk(n) === 1 }
