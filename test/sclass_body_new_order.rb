# Singleton class body `new`/`allocate`: lexical-before-superclass constant
# lookup and argument evaluation before the constructor-availability guard.

# 1. Outer lexical constant wins over superclass constant (`Outer::Target` vs `Parent::Target`)
module Outer1
  class Target; end
end
class Parent1
  class Target; end
end
module Outer1
  class Child1 < Parent1
    class << Target
      class << ::Outer1::Target
        def self.new = :outer1_ok
      end
      p [:lex_over_super_hit, new]
    end
  end
end

# 2. When only `Parent2::Target` defines `self.new`, `Outer2::Target` still raises TypeError
module Outer2
  class Target; end
end
class Parent2
  class Target; end
end
class << Parent2::Target
  def self.new = :parent2_only
end
module Outer2
  class Child2 < Parent2
    class << Target
      p [:lex_over_super_miss, (begin; new; rescue TypeError => e; [e.class, e.message]; end)]
    end
  end
end

# 3. Superclass constant is used when no outer lexical namespace defines it
class Parent3
  class Target3; end
end
class << Parent3::Target3
  def self.new = :from_parent3
end
module Outer3
  class Child3 < Parent3
    class << Target3
      p [:super_fallback, new]
    end
  end
end

# 4. Outer lexical superclass is not searched before top-level constant
class OuterSup4
  class TopT4; end
end
class TopT4; end
class << OuterSup4::TopT4
  def self.new = :from_outer_sup4
end
class Outer4 < OuterSup4
  class Child4
    class << TopT4
      p [:outer_sup_not_searched, (begin; new; rescue TypeError; :te; end)]
    end
  end
end

# 5. Qualified relative path `A::B` resolves `A` lexically before superclass
module Outer5
  class A
    class B; end
  end
end
class Parent5
  class A
    class B; end
  end
end
class << Outer5::A::B
  def self.new = :outer5_ab
end
module Outer5
  class Child5 < Parent5
    class << A::B
      p [:qual_lex_over_super, new]
    end
  end
end

# 6. Inherited nested constant `Sub6::Inner` and `::Sub6::Inner`
class Base6
  class Inner; end
end
class Sub6 < Base6; end
class << Base6::Inner
  def self.new = :base6_inner
end
class << Sub6::Inner
  p [:inherited_nested_rel, new]
end
class << ::Sub6::Inner
  p [:inherited_nested_rooted, new]
end

# 7. Exact repro: argument installs `self.new` before the constructor guard runs
class K7; end
$k7_calls = 0
def install7
  $k7_calls += 1
  class << K7
    def self.new(value) = [:custom7, value]
  end
  :installed7
end
def run7
  class << K7
    p [:arg_install_exact, new(install7)]
    def self.new(value) = [:later7, value]
  end
end
run7
p [:k7_calls, $k7_calls]

# 8. Raising case (side effect runs once, then TypeError), installing case (`:custom`),
#    and second call hitting `:later`
class K8; end
$k8_log = []
def arg8(do_install)
  $k8_log << [:arg8, do_install]
  if do_install
    class << K8
      def self.new(value) = [:custom8, value]
    end
  end
  do_install
end
def run8(do_install, define_later)
  $k8_do = do_install
  $k8_later = define_later
  class << K8
    res = begin
      new(arg8($k8_do))
    rescue TypeError => e
      [e.class, e.message]
    end
    p [:run8, $k8_do, res]
    if $k8_later
      def self.new(value) = [:later8, value]
    end
  end
end
run8(false, false)
run8(true, true)
run8(false, false)
p [:k8_log, $k8_log]

# 9. Left-to-right positional arg evaluation and local capture before mutation
class K9; end
$k9_log = []
def install9
  $k9_log << :install9
  class << K9
    def self.new(a, b) = [:k9, a, b]
  end
  :second
end
def run9
  class << K9
    x = 1
    p [:pos_order, new(x, (x = 2; install9))]
    p [:pos_x_after, x]
  end
end
run9
p [:k9_log, $k9_log]

# 10. Keyword arguments evaluated once in order before guard (both raising and installing)
class K10; end
$k10_log = []
def kw_a(tag)
  $k10_log << [:a, tag]
  tag
end
def kw_b(do_install)
  $k10_log << [:b, do_install]
  if do_install
    class << K10
      def self.new(a:, b:) = [:kw10, a, b]
    end
  end
  do_install
end
def run10(tag, do_install)
  $k10_tag = tag
  $k10_do = do_install
  class << K10
    res = begin
      new(a: kw_a($k10_tag), b: kw_b($k10_do))
    rescue TypeError
      :te
    end
    p [:kw10_res, $k10_tag, res]
  end
end
run10(:miss, false)
run10(:hit, true)
p [:k10_log, $k10_log]

# 11. Splat argument whose `to_a` runs once before guard and installs `self.new`
class K11; end
$k11_log = []
class SplatBox11
  def initialize(do_install)
    @do_install = do_install
  end
  def to_a
    $k11_log << [:to_a, @do_install]
    if @do_install
      class << K11
        def self.new(*args) = [:splat11, args]
      end
    end
    [10, 20]
  end
end
def run11(box)
  $k11_box = box
  class << K11
    res = begin
      new(*$k11_box)
    rescue TypeError
      :te
    end
    p [:splat11_res, res]
  end
end
run11(SplatBox11.new(false))
run11(SplatBox11.new(true))
p [:k11_log, $k11_log]

# 12. Inline conditional `def self.new` inside argument expression
class K12; end
def run12(flag)
  $k12_f = flag
  class << K12
    res = begin
      new((def self.new(v) = [:inline12, v] if $k12_f; :val12))
    rescue TypeError
      :te
    end
    p [:inline12_res, $k12_f, res]
  end
end
run12(false)
run12(true)

# 13. Block literal passed to guarded `new(install)` (block not called on TypeError)
class K13; end
$k13_blk = 0
$k13_seen = nil
def install13(do_install)
  if do_install
    class << K13
      def self.new(v)
        yield(v)
        [:new13, v]
      end
    end
  end
  do_install ? :yes13 : :no13
end
def run13(do_install)
  $k13_do = do_install
  class << K13
    res = begin
      new(install13($k13_do)) { |v| $k13_blk += 1; $k13_seen = v }
    rescue TypeError
      :te
    end
    p [:blk13_res, $k13_do, res, $k13_seen]
  end
end
run13(false)
run13(true)
p [:k13_blk, $k13_blk]

# 14. `allocate` with argument installing `self.allocate` vs raising ArgumentError
class K14; end
$k14_log = []
def install14(do_install)
  $k14_log << do_install
  if do_install
    class << K14
      def self.allocate(v) = [:alloc14, v]
    end
  end
  do_install ? 77 : 88
end
def run14(do_install)
  $k14_do = do_install
  class << K14
    res = begin
      allocate(install14($k14_do))
    rescue ArgumentError => e
      [e.class, e.message]
    end
    p [:alloc14_res, $k14_do, res]
  end
end
run14(false)
run14(true)
p [:k14_log, $k14_log]

# 15. Nested `class << self; def new` installed by argument
class K15; end
def install15(do_install)
  if do_install
    class << K15
      class << self
        def new(v) = [:nested15_custom, v]
      end
    end
  end
  do_install
end
def run15(do_install)
  $k15_do = do_install
  class << K15
    p [:nested15_res, $k15_do, new(install15($k15_do))]
    class << self
      def new(v) = [:nested15_later, v]
    end
  end
end
run15(true)
run15(false)

# 16. Operand shapes: assignment, receiver, binary op, nested `new(new(install))`
class K16; end
def install16_str
  class << K16
    def self.new(v) = v.to_s
  end
  "hello"
end
class K16b; end
def install16_num
  class << K16b
    def self.new(v) = v * 2
  end
  10
end
class K16c; end
def install16_nest
  class << K16c
    def self.new(v) = v + 1
  end
  5
end
def run16
  class << K16
    x = new(install16_str)
    p [:op_assign, x]
    p [:op_recv, new(install16_str).upcase]
  end
  class << K16b
    p [:op_binop, new(install16_num) + 5]
  end
  class << K16c
    p [:op_nested, new(new(install16_nest))]
  end
end
run16

# 17. Repro: `new(**h)` after `run` installs deferred `def self.new`
class K17; end
def install17
  class << K17
    def self.new(a: 0, b: 0) = [:custom17, a, b]
  end
  1
end
def run17
  class << K17
    h = { a: 3, b: 4 }
    p [:kw_repro_first, new(a: install17, b: 2)]
    p [:kw_repro_splat, new(**h)]
    def self.new(a: 0, b: 0) = [:later17, a, b]
  end
end
run17

# 18. Repro: `new(2, &b)` after `run` installs deferred `def self.new`
class K18; end
def install18
  class << K18
    def self.new(v, &b) = [:custom18, v, b ? b.call(v) : :nob]
  end
  1
end
def run18
  class << K18
    b = ->(x) { x * 10 }
    p [:blk_repro_first, new(install18)]
    p [:blk_repro_call, new(2, &b)]
    def self.new(v, &b) = [:later18, v, b ? b.call(v) : :nob]
  end
end
run18

# 19. Guarded `new(**install_kw($f))` and mixed `a: (x += 1), **($f ? install(x) : { b: x })`
class K19; end
$k19_log = []
def install_kw19(do_install)
  $k19_log << [:kw19, do_install]
  if do_install
    class << K19
      def self.new(a: 0, b: 0) = [:k19_inst, a, b]
    end
  end
  { a: 7, b: 8 }
end
def run19(flag)
  $k19_f = flag
  class << K19
    res = begin
      new(**install_kw19($k19_f))
    rescue TypeError
      :te19
    end
    p [:k19_res, $k19_f, res]
  end
end
run19(false)
run19(true)
p [:k19_log, $k19_log]

class K20; end
$k20_log = []
def install20(x)
  $k20_log << [:inst20, x]
  class << K20
    def self.new(a: 0, b: 0) = [:k20_inst, a, b]
  end
  { b: x * 10 }
end
def run20(flag)
  $k20_f = flag
  class << K20
    x = 1
    res = begin
      new(a: (x += 1), **($k20_f ? install20(x) : { b: x }))
    rescue TypeError
      :te20
    end
    p [:k20_res, $k20_f, res, x]
  end
end
run20(false)
run20(true)
p [:k20_log, $k20_log]

# 20. Guarded `new(arg_fn, &BlkBox.new($inst))` — arg_fn and to_proc run once in CRuby order
class K21; end
$k21_log = []
def arg21(tag)
  $k21_log << [:arg21, tag]
  tag
end
class BlkBox21
  def initialize(do_install)
    $k21_log << [:box_init, do_install]
    @do_install = do_install
  end
  def to_proc
    $k21_log << [:to_proc, @do_install]
    if @do_install
      class << K21
        def self.new(v, &b) = [:k21_inst, v, b ? b.call(v) : :nob]
      end
    end
    ->(x) { [:from_blk21, x] }
  end
end
def run21(flag)
  $k21_f = flag
  class << K21
    res = begin
      new(arg21($k21_f ? :yes : :no), &BlkBox21.new($k21_f))
    rescue TypeError
      :te21
    end
    p [:k21_res, $k21_f, res]
  end
end
run21(false)
run21(true)
p [:k21_log, $k21_log]

# 21. Zero-arg guarded `new(&BlkBox22.new($f))`
class K22; end
$k22_log = []
class BlkBox22
  def initialize(do_install)
    @do_install = do_install
  end
  def to_proc
    $k22_log << [:tp22, @do_install]
    if @do_install
      class << K22
        def self.new(&b) = [:k22_inst, b ? b.call : :nob]
      end
    end
    -> { :blk22 }
  end
end
def run22(flag)
  $k22_f = flag
  class << K22
    res = begin
      new(&BlkBox22.new($k22_f))
    rescue TypeError
      :te22
    end
    p [:k22_res, $k22_f, res]
  end
end
run22(false)
run22(true)
p [:k22_log, $k22_log]

# 22. Soundness: unrewritable `allocate(*a)` prevents stale rename of `def self.allocate`
class K23; end
def install23
  class << K23
    def self.allocate(v) = [:k23_inst, v]
  end
  10
end
def run23(do_first)
  $k23_do = do_first
  class << K23
    if $k23_do
      p [:k23_first, allocate(install23)]
    end
    def self.allocate(v) = [:k23_later, v]
    a = [99]
    p [:k23_splat, allocate(*a)]
  end
end
run23(false)
