# The error of a class value without the accessor another class has on its own
# side tells the class as its receiver, and a module for a module.
class A
  class << self
    attr_accessor :tone
  end
end
class B; end
class C
  class << self
    attr_accessor :tone
  end
end
A.tone = 1
def ask(o)
  p o.instance_eval { tone }
rescue NameError => e
  p e.class, e.message, e.receiver, e.name
end
ask(A); ask(C); ask(B); ask(String)
def dot(o)
  p o.tone
rescue NameError => e
  p e.class, e.message, e.receiver, e.name
end
dot(A); dot(B)
module M; end
dot(M); ask(M)
class D
  class << self
    attr_accessor :tone
    private :tone
  end
end
dot(D)
def set(o)
  o.tone = 3
rescue NoMethodError => e
  p e.message, e.receiver, e.name
end
set(B); set(M); set(D); p D.instance_eval { tone }
