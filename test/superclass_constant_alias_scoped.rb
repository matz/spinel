# Superclass constants looked up where the class header stands: a module's
# own constant of a name the top level also writes, a builtin named through
# a constant, and a constant that holds a class a call made.
class S; end
class U; end
Q = S
module M
  Q = U
  class C < S; end
  begin
    class C < Q; def x = 1; end
  rescue TypeError => e
    puts "mismatch: #{e.message}"
  end
end
p M::C.new.respond_to?(:x)

R = U
module N
  R = S
  class C < S; end
  class C < R; def y = 2; end
end
p N::C.new.y

class E < Errno::ENOENT; end
EA = Errno::EACCES
begin
  class E < EA; end
rescue TypeError
  puts "mismatch E"
end
p E.superclass

St = Struct.new(:a)
class F < St; end
begin
  class F < Struct; def z = 1; end
rescue TypeError => e
  puts "mismatch: #{e.message}"
end
class F < St; def w = a + 1; end
p F.new(1).w
