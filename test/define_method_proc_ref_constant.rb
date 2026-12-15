# define_method with `&` of a Proc held in a constant runs the Proc as the
# method's body.
class FromConstant
  BODY = proc { "called" }
  define_method :from_proc, &BODY
end
p FromConstant.new.from_proc
