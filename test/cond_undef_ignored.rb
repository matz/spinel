class P; def a = 1; end
class U < P
  def a = 3
  undef a if $stdout.tty? == false
end
p (U.new.a rescue "nm")
