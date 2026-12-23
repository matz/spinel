# A `class << self` alias of a Class or Module builtin (name, to_s, inspect)
# runs the builtin on the receiving class: a bare call in a class method a
# subclass's call reaches, and a call on the subclass's constant.
class C
  class << self
    alias_method :orig_name, :name
  end
  def self.name = "C!" + orig_name
end
class Sub < C; end
p C.name, Sub.name

class D
  class << self
    alias orig_to_s to_s
    alias_method :orig_inspect, :inspect
  end
end
class E < D; end
p D.orig_to_s, E.orig_to_s, D.orig_inspect, E.orig_inspect

class F
  singleton_class.alias_method :orig_name, :name
  def self.tag = "<#{self.orig_name}>"
end
class G < F; end
p F.orig_name, G.orig_name, F.tag, G.tag

