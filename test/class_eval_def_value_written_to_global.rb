class A
  def self.mk(flag)
    $g = (A.class_eval { def zz_a; :zz_a; end } if flag)
  end
end
A.mk(false)
a = A.new
p [a.respond_to?(:zz_a), (a.zz_a rescue $!.class)]
A.mk(true)
p [a.respond_to?(:zz_a), (a.zz_a rescue $!.class)]
p $g

module M
  def self.mk(flag)
    $h ||= (M.module_eval { def zz_m; :zz_m; end } if flag)
  end
end
class B
  include M
end
M.mk(false)
b = B.new
p [b.respond_to?(:zz_m), (b.zz_m rescue $!.class)]
M.mk(true)
p [b.respond_to?(:zz_m), (b.zz_m rescue $!.class)]

$n = 0
def bump; $n += 1; end
class C
  def self.mk
    bump
    C.class_eval { def zz_c; :zz_c; end } if $n > 1
  end
end
C.mk
p (C.new.zz_c rescue $!.class)
C.mk
p C.new.zz_c
