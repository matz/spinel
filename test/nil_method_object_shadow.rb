class Object; def w = "obj"; end
class NilClass; def w = "nilw"; end
def mk(f) = f ? 7 : nil
p mk(false).w
p mk(true).w
