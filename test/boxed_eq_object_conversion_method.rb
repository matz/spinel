# A reopened Object answers for a class without its own, whatever the parameters; a class that hides it does not.
class Object
  def to_ary(x) = [x]
  def to_hash(x) = {x => x}
end
class Z
  def ==(o) = true
end
class Y < Z
  private :to_ary, :to_hash
end
class X < Z
  undef_method :to_ary
  undef_method :to_hash
end
class B < BasicObject
  def ==(o) = true
end
x = [Z.new, Y.new, X.new]
x.each { |e| p [1] == e, ({a: 1}) == e }
