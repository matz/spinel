# The arguments of a mixin are read before the first that is no module raises.
module M; end
class K1; end
def t(x) = (p x; x)

begin
  class A; include [t(1)]; end
rescue TypeError => e
  puts e.message
end
begin
  class A; extend "#{t(2)}", { a: t(3) }.freeze; end
rescue TypeError => e
  puts e.message
end
begin
  class A; prepend M, (t(4)..t(5)); end
rescue TypeError => e
  puts e.message
end
begin
  class A
    class << self; include 3, [t(6)]; end
  end
rescue TypeError => e
  puts e.message
end
begin
  class A; include [Missing]; end
rescue NameError => e
  puts e.name
end
begin
  class A; include 3, Missing; end
rescue NameError => e
  puts e.name
end
p A.include?(M)

# the block argument is read behind the others, and converted
begin
  class A; include 3, t(7), &t(:to_s); end
rescue TypeError => e
  puts e.message
end
begin
  class A; prepend 3, &t(8); end
rescue TypeError => e
  puts e.message
end
begin
  class A; extend 3, &nil; end
rescue TypeError => e
  puts e.message
end

begin
  Class.new { include 1.5, "a", :b }
rescue TypeError => e
  puts e.message
end

# the ones ahead of a constant defined nowhere, or further down, are read first
begin
  class A; include [t(9)], Missing, [t(10)]; end
rescue NameError => e
  puts e.message
end
begin
  class A; prepend K1, t(11), M::Nope; end
rescue NameError => e
  puts e.message
end
begin
  class A; extend "#{t(12)}", Later; end
rescue NameError => e
  puts e.message
end
module Later; end
