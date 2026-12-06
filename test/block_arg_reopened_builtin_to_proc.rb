# A typed builtin value or a program object as a `&` argument, where a
# reopened builtin class or Object defines to_proc: the value converts
# through that method, as CRuby's `&` calls it, and the method's proc
# reads an Integer's or a Float's self.
class Array
  def to_proc = proc { |v| [:arr, self, v] }
end
class Integer
  def to_proc = proc { |v| [:int, self, v] }
end
class Float
  def to_proc = proc { |v| v * self }
end
class Object
  def to_proc = proc { |v| [:obj, v] }
end
class Q; end

def ap(&b) = b.call(7)
p ap(&[9]), ap(&5), ap(&Q.new)
p [1, 2].map(&[9]), [1, 2].map(&10), [3].map(&Q.new)
# (a proc made in a reopened Integer's or Float's method holds its self as the value)
p ap(&1.5), [1, 2].map(&0.5)
pr = 6.to_proc
p ap(&pr)
def t = (yield rescue [$!.class, $!.message])
p t { 3 }, t { raise "e" }
