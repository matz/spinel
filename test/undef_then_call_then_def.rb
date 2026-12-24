class P; def a = 1; end
class Q < P
  undef a
  def self.go = (new.a rescue "nm")
  puts go
  def a = 10
  puts go
end
