# A super_method of an alias names the builtin method its super looks up:
# Kernel#to_s, not Kernel#fresh.
# spinel: reject-unsupported: Method#super_method is not supported where the method behind is a builtin's (Kernel#to_s)
class C
  def to_s = "c"
  alias fresh to_s
end
p C.new.method(:fresh).super_method
