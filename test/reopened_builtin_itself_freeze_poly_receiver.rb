class Integer; def itself = :ii; def freeze = :fz; end
class String; def itself = :si; def freeze = :sf; end
x = [1, "s", :a]
p x.map { |v| v.itself }
p x.map { |v| v.freeze }
p x.each_with_index.map { |v, i| v.freeze }
v = x[0]
p v.itself
p x.first.freeze, x[1].itself
