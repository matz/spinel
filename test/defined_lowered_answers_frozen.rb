# defined?'s answers are frozen Strings. These two are written by the
# lowering, not the parser: an ivar of a reopened builtin's instance, kept
# beside the object rather than in a field, and super in a module's
# included hook, which reaches Module#included.
class Array
  def tag!(v) = (@tag = v)
  def tagged = defined?(@tag)
end
a = [1, 2]
p a.tagged
a.tag!(:x)
t = a.tagged
p [t, t.frozen?]
u = a.tagged + "!"
p [u, u.frozen?]

module Hook
  def self.included(base)
    s = defined?(super)
    p [s, s.frozen?, base]
  end
end
class User
  include Hook
end
