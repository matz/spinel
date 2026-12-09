# A define_singleton_method in a module's method, which an extend copies onto
# the class's singleton side, defining the very name it is called by: CRuby
# runs the module's method first (1) and the singleton method from then on
# (2). Its block reads none of the method's locals, which tell a class that
# has run it, so it is refused at compile time.
module M
  def memo
    define_singleton_method(:memo) { 2 }
    1
  end
end

class A
  extend M
end

p A.memo
p A.memo
