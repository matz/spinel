# A real splatted call to a shared-name method (`push`) on a polymorphic
# receiver must still treat the splatted argument as potentially holding a
# Symbol for `&x` Symbol-to-Proc dispatch (both Symbol and Proc branches work).
class Mapper
  def push(x)
    ["ab"].map(&x)
  end
end

def run_push(use_mapper, use_sym)
  r = use_mapper ? Mapper.new : []
  arg = use_sym ? :upcase : ->(s) { s.reverse }
  r.push(*[arg])
end

p run_push(true, true)
p run_push(true, false)
p run_push(false, true)
