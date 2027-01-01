# A method_missing is told the name the program wrote, detect or to_h with a block among them, also by a send of a name
# the run gives, and a class whose own hook takes the call is reached beside an Array.
class Obj
  def method_missing(n, *a, &b) = [n, a]
end
class Cls
  def self.method_missing(n, *a, &b) = [n, a]
end
class Bare; end
def go(v) = [v.detect { |x| x }, v.to_h { |x| [x, 1] }, v.collect_concat { |x| x }, v.find_all { |x| x }, v.collect { |x| x }]
p go([1, 2]), go(Obj.new), go(Cls)
o = Obj.new
p o.detect { 1 }, o.to_h { 1 }, o.find_all { 1 }, o.find { 1 }, o.reduce { 1 }, o.entries, o.member?(1)
p Cls.detect { 1 }, Cls.to_h { 1 }, Cls.find_all { 1 }, Cls.reduce(1), Cls.collect { 1 }
def one(v) = v.detect { |x| x }
begin
  one(Bare.new)
rescue NoMethodError => e
  puts e.message
end
p one([3])
def se(v, n) = v.public_send(n) { |x| [x, x] }
p se(Obj.new, :detect), se(Cls, :to_h), se([4], :to_h), se(Obj.new, :filter_map)
def sf(v, n) = v.public_send(n) { |x| [x, x] }
p sf(Obj.new, :map), sf(Obj.new, :sort_by), sf(Obj.new, :select), sf(Obj.new, :any?), sf(Obj.new, :count), sf([4], :map)
