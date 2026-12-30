# super in a module function's instance side reaches the module its own module includes.
def t; p yield; rescue NoMethodError => e; puts e.message.sub(/0x\h+/, ""); end
module F
  module M; def f = 1; end
  include M
  def f() = super
  module_function :f
  public :f
end
class D; include F; end
t { D.new.f }
t { F.f }
module G
  module M; def f = 1; end
  include M
  def f() = super + 1
  module_function :f
end
class DG; include G; def g = f; end
t { DG.new.g }
t { DG.new.send(:f) }
t { DG.new.f }
module H
  module M; def f(a, b = 2) = [a, b]; end
  include M
  module_function
  def f(a, b = 3) = super
end
class DH; include H; def g = f(1); end
t { DH.new.g }
t { H.f(1) }
module K
  def f() = super
  module_function :f
  public :f
end
class B; def f = :b; end
class DK < B; include K; end
t { DK.new.f }
t { K.f }
module L
  module M; def f = 1; end
  extend M
  include M
  def f() = super
  module_function :f
end
t { L.f }
module P1
  module M; def f = 1; def g = 5; end
  include M
  def f() = 2
  module_function :f
  public :f
end
class DP; include P1; end
t { DP.new.f }
t { DP.new.g }
t { P1.f }
module P2
  module M; def f = 1; end
  def f() = 2
  module_function :f
  include M
end
class D2; include P2; def g = f; end
t { D2.new.g }
module P3
  module M; def f = 1; end
  def f() = super + 10
  module_function :f
  public :f
  include M
end
class D3; include P3; end
t { D3.new.f }
class D4; def f = 7; include P3; end
t { D4.new.f }
class D5; include P3; def f = super + 100; end
t { D5.new.f }
module P6; include P3; end
class D6; include P6; end
t { D6.new.f }



t { D3.new.method(:f).owner }
t { D3.ancestors.take(3) }
