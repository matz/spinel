# A body's call of a method that define_methods a name the compiler cannot
# read (a parameter a call gives from the run time) is refused where it
# stands. It used to be skipped as a declaration the macro form had taken,
# which expanded it for no name, so the method was missing and a later call
# raised NoMethodError where CRuby defines it.
class Module
  def declare(name)
    define_method(name) { name }
  end
end
module M
  declare(ENV.fetch("DECLARED", "k"))
end
class C; include M; end
p C.new.k
