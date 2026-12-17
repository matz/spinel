# A reopening of Class (a class body or Class.class_eval) inside a
# top-level begin ... end is the Class reopening, as one outside it is.
class Module
  def kt = "module"
end
begin class Class
  def kt = "class"
end end
begin
  Class.class_eval do
    def ke = "eval"
  end
end
begin class Module
  def km = "mod"
end end
class A; end
module M; end
puts A.kt, M.kt, A.ke, A.km, M.km
