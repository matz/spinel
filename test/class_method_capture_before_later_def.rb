# A Method of a class's own name, to_s or superclass made ahead of a later
# def of the name binds the builtin, as the plain call there does.

class C; end
class D < C; end
module M; end

def bind(k) = k.method(:name).call
def text(k) = k.to_s
def made(k) = k.method(:to_s).call
def sup(k) = k.superclass
def extra(k) = k.blip

lc = C
held = lc.method(:name)
p lc.method(:name).call, C.method(:name).call, bind(D), bind(M)
p text(C), made(C), C.to_s
p sup(D), D.superclass
begin
  extra(C)
rescue NoMethodError => e
  puts e.class
end

class C; def self.name = "later"; end
p lc.method(:name).call, C.method(:name).call, bind(C), bind(M)
p held.unbind.class

class Module
  def to_s = "module text"
  def blip = "blip"
end
p text(C), made(C), C.to_s, text(M)
p extra(C), extra(M)

class Class; def superclass = "none"; end
p D.superclass
