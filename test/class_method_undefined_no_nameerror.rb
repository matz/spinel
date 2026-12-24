class P; def self.k = 1; end
class Q < P; end
begin; Q.method(:zz); puts "no raise"; rescue NameError => e; puts "NE"; end
begin; P.method(:zz); puts "no raise"; rescue NameError => e; puts "NE"; end
begin; m = Q.method(:zz); puts "no raise #{m.class}"; rescue NameError => e; puts "NE"; end
x = (Q.method(:zz) rescue :err)
p x.class
