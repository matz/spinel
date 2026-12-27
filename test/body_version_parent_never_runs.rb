# A method body's version of a name is the first the class has, where a superclass has a body that would make one too but
# never runs, and where the class the body runs on is not known: before it runs, there is no method.
class A
  def self.never
    define_method(:m) { "never" }
    nil
  end
end
class B < A
  def self.make
    define_method(:m) { "made" }
    nil
  end
end
def show_m = puts((B.new.m rescue "none"))
show_m
B.make
show_m

class C
  def o = "o"
  def self.name_it
    alias_method(:n, :o)
    nil
  end
end
class D < C
end
def show_n = puts([C, D].map { |k| (k.new.n rescue "none") }.join(" "))
show_n
k = C
k.name_it
show_n

# the method above the class that copied the name is found until then
class G
  def r = "top"
end
class H < G
  def s = "s"
  def self.rename
    alias_method(:r, :s)
    nil
  end
end
class I < H
end
def show_r = puts([G, H, I].map { |x| x.new.r }.join(" "))
show_r
h = H
h.rename
show_r
