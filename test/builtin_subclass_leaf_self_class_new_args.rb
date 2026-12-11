# self.class.new(args) in an instance method of a String, Array or Hash
# subclass that nothing inherits from builds an instance of that class from
# the builtin's arguments. The leaf class's constructor takes no arguments, and
# the call was emitted as one that passed them, which did not compile.

class S < String
  def wrap = self.class.new("[" + self + "]")
  def blank = self.class.new
end

class A < Array
  def twice = self.class.new(self + self)
  def sized = self.class.new(2, 0)
end

class H < Hash
  def with_default = self.class.new(0)
end

w = S.new("a").wrap.wrap
p w, w.class, S.new("a").blank, S.new("a").blank.class
t = A.new([1, 2]).twice
p t, t.class, A.new([]).sized, A.new([]).sized.class
h = H.new.with_default
p h[:missing], h.class
