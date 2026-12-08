# Singleton prepend followed by extend preserves alias capture, visibility,
# later-extend superseding, hidden prepend-layer super chains, and late-extend
# statement-point guards.

module P1
  def value; "P1"; end
end
module E1
  def value; "E1"; end
  alias other value
  alias secret value
  private :secret
end
class C1
  class << self
    prepend P1
  end
  extend E1
end
puts "c1=#{C1.value},#{C1.other}"
begin
  C1.secret
  puts "c1_sec=public"
rescue NoMethodError
  puts "c1_sec=private(#{C1.send(:secret)})"
end

module E2a
  def value; "E2a"; end
  alias other value
end
module E2b
  def value; "E2b"; end
  alias other value
end
class C2
  class << self
    prepend P1
  end
  extend E2a
  extend E2b
end
puts "c2=#{C2.value},#{C2.other}"

module R3
  def f; "R3"; end
end
module P3
  include R3
  def f; "P3>" + super; end
end
module E3
  def f; "E3"; end
end
class C3
  class << self
    prepend P3
  end
  extend E3
end
puts "c3=#{C3.f}"

module E4
  def value; "E4"; end
  alias other value
end
class C4
  class << self
    prepend P1
  end
end
before = begin
  C4.other
rescue NoMethodError
  "missing"
end
C4.extend(E4)
puts "c4=#{before},#{C4.value},#{C4.other}"
