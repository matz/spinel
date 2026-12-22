# A `class << self` alias of a Class builtin (name, to_s, inspect) runs the
# builtin for the aliasing class even where a class below it defines a class
# method of the alias's name: each class runs its own answer.
class C
  class << self
    alias_method :orig_name, :name
  end
  def self.name = "C!" + orig_name
end
class Sub < C
  def self.orig_name = "sub"
end
class Grand < Sub; end
class Other < C; end
p C.name, Sub.name, Grand.name, Other.name

class D
  class << self
    alias orig_to_s to_s
    alias_method :orig_inspect, :inspect
  end
  def self.tag = "<#{self.orig_to_s}|#{self.orig_inspect}>"
end
class E < D
  def self.orig_to_s = "e"
end
class F < E
  def self.orig_inspect = "f"
end
class G < D; end
p D.tag, E.tag, F.tag, G.tag
p D.orig_to_s, E.orig_to_s, F.orig_inspect, G.orig_inspect

class H
  class << self
    alias_method :oi, :inspect
  end
  def self.tag = "#{self.oi}|#{x}"
  def self.x = 1
end
class I < H
  def self.x = 2
  def self.own = "#{oi}/#{self.oi}"
end
class J < I
  def self.oi = "j"
end
class K < I; end
p H.tag, I.tag, J.tag, K.tag
p I.own, J.own, K.own
