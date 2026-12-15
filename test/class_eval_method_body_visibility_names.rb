# A visibility word that names methods (`private :m`) in a class_eval
# block in a method's body changes them when the method runs, as it does
# in a class method's body.
class A
  def z = 1
  def w = 2
  def v = 3
  def u = 4
  def cmp(o) = o.u
end

def setup
  A.class_eval do
    private :w, "v"
    protected :u
    def q = 1
    private :q
  end
end

p A.private_method_defined?(:w)
p A.new.w
setup if ARGV.empty?
p A.private_method_defined?(:w)
p A.private_method_defined?(:v)
p A.protected_method_defined?(:u)
p A.private_method_defined?(:q)
p A.public_method_defined?(:z)
p A.new.cmp(A.new)
begin
  A.new.v
rescue NoMethodError => e
  p e.message
end

# a word that only names, with other statements in the block
class B
  def b = 1
end
def setup_b
  B.class_eval do
    private :b
    nil
  end
end
setup_b
p B.private_method_defined?(:b)

# a name the class has no method of raises NameError where the word runs;
# the def ahead of it is made, the one after it is not
class C
end
def setup_c
  C.class_eval do
    def c1 = 1
    private :nope
    def c2 = 2
  end
  p :unreached
end
begin
  setup_c
rescue NameError => e
  p e.message
end
p C.new.c1
p C.method_defined?(:c2)

# never run: nothing changes
class D
  def d = 1
end
def never_d
  D.class_eval do
    private :d
  end
end
p D.new.d
