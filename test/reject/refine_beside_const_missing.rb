# A bare target the program's const_missing may answer with a value no Class
# or Module (TypeError): the refinement is refused.
class A; class X; end; end
class Module
  def const_missing(n) = 1
end
module M
  refine X do
  end
end
