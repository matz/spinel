# A call in a lambda, whose place in the load the compiler cannot tell, of a
# name that a module the top level includes answers and that a later
# top-level def makes private: the module's method until the def runs, the
# private method's NoMethodError after it.
module M
  def kb = :module
end
include M
lit = -> { 1.kb }
any = ->(x) { x.kb }
p lit.call
p any.call(1)
p any.call("s")
p any.call(nil)
def kb = :top
begin
  lit.call
rescue NoMethodError => e
  puts e.message
end
[1, "s", nil].each do |v|
  begin
    any.call(v)
  rescue NoMethodError => e
    puts e.message
  end
end
