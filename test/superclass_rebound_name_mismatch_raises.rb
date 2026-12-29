# T names another class at the second header (T = S in M), so the header
# raises at run time, as CRuby does, and the program can rescue it.
class S; end
class T; end
module M
  class C < T; end
  T = S
  begin
    class C < S; def x = 1; end
  rescue TypeError => e
    puts e.message
  end
end
p M::C.superclass, M::C.new.respond_to?(:x)
