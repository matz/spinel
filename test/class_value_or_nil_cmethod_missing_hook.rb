# A call on a value that holds a Class of the program or nil (an Array's
# element), where no class answers the name: the class-side method_missing
# of a class that has one, NoMethodError naming the method for a class
# without one and for nil, as in CRuby.
class Hooked
  def self.method_missing(name, *args) = [:hooked, name, args]
end
class Bare
  def self.hi = :hi
end
KS = [Hooked, Bare]
[0, 1, 2].each do |i|
  k = KS[i]
  begin
    p k.zork(i)
  rescue NoMethodError => e
    p [e.message, e.name, e.args]
  end
end
