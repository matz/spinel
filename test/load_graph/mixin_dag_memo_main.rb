# Regression test for #13968: shared-module mixin DAGs must not walk paths
# exponentially in the load record (lr_const_in, lr_search, lr_walk).

# 1. Symmetric 24-level mixin DAG (50 modules, 2^24 paths)
module A0; C0 = 7; def m0; 1; end; end
module B0; def m1; 2; end; end
module A1; include A0; include B0; end
module B1; include A0; include B0; end
module A2; include A1; include B1; end
module B2; include A1; include B1; end
module A3; include A2; include B2; end
module B3; include A2; include B2; end
module A4; include A3; include B3; end
module B4; include A3; include B3; end
module A5; include A4; include B4; end
module B5; include A4; include B4; end
module A6; include A5; include B5; end
module B6; include A5; include B5; end
module A7; include A6; include B6; end
module B7; include A6; include B6; end
module A8; include A7; include B7; end
module B8; include A7; include B7; end
module A9; include A8; include B8; end
module B9; include A8; include B8; end
module A10; include A9; include B9; end
module B10; include A9; include B9; end
module A11; include A10; include B10; end
module B11; include A10; include B10; end
module A12; include A11; include B11; end
module B12; include A11; include B11; end
module A13; include A12; include B12; end
module B13; include A12; include B12; end
module A14; include A13; include B13; end
module B14; include A13; include B13; end
module A15; include A14; include B14; end
module B15; include A14; include B14; end
module A16; include A15; include B15; end
module B16; include A15; include B15; end
module A17; include A16; include B16; end
module B17; include A16; include B16; end
module A18; include A17; include B17; end
module B18; include A17; include B17; end
module A19; include A18; include B18; end
module B19; include A18; include B18; end
module A20; include A19; include B19; end
module B20; include A19; include B19; end
module A21; include A20; include B20; end
module B21; include A20; include B20; end
module A22; include A21; include B21; end
module B22; include A21; include B21; end
module A23; include A22; include B22; end
module B23; include A22; include B22; end
module A24; include A23; include B23; end
module B24; include A23; include B23; end
class DagCls
  include A24
  def m0; super + 1; end
end
p [A24.ancestors.size, DagCls.new.m0, DagCls.new.m1, DagCls::C0]

# 2. Asymmetric 24-level mixin DAG (different path depths to shared modules)
module X0; CX = 9; def fx; 10; end; end
module Y1; include X0; end
module X1; include Y1; include X0; end
module Y2; include X1; end
module X2; include Y2; include X1; end
module Y3; include X2; end
module X3; include Y3; include X2; end
module Y4; include X3; end
module X4; include Y4; include X3; end
module Y5; include X4; end
module X5; include Y5; include X4; end
module Y6; include X5; end
module X6; include Y6; include X5; end
module Y7; include X6; end
module X7; include Y7; include X6; end
module Y8; include X7; end
module X8; include Y8; include X7; end
module Y9; include X8; end
module X9; include Y9; include X8; end
module Y10; include X9; end
module X10; include Y10; include X9; end
module Y11; include X10; end
module X11; include Y11; include X10; end
module Y12; include X11; end
module X12; include Y12; include X11; end
module Y13; include X12; end
module X13; include Y13; include X12; end
module Y14; include X13; end
module X14; include Y14; include X13; end
module Y15; include X14; end
module X15; include Y15; include X14; end
module Y16; include X15; end
module X16; include Y16; include X15; end
module Y17; include X16; end
module X17; include Y17; include X16; end
module Y18; include X17; end
module X18; include Y18; include X17; end
module Y19; include X18; end
module X19; include Y19; include X18; end
module Y20; include X19; end
module X20; include Y20; include X19; end
module Y21; include X20; end
module X21; include Y21; include X20; end
module Y22; include X21; end
module X22; include Y22; include X21; end
module Y23; include X22; end
module X23; include Y23; include X22; end
module Y24; include X23; end
module X24; include Y24; include X23; end
class AsymCls
  include X24
  def fx; super + 1; end
end
p [X24.ancestors.size, AsymCls.new.fx, AsymCls::CX]

# 3. Conditional vs definite path to a shared module (lr_const_in & lr_search)
module SharedBase; VAL = 42; def ping; :base; end; end
module SharedLeft; include SharedBase; end
module SharedRight; include SharedBase; end
class CondDiamond
  include SharedLeft
  include SharedRight if ARGV[0] == "cond"
  def read_val; VAL; end
end
p [CondDiamond.new.read_val, CondDiamond.new.ping]

# 4. Two-phase super walk across a module shared between prepend and include
module SharedStep; def step; [:shared]; end; end
module PreStep; include SharedStep; def step; [:pre] + super; end; end
module MidStep; def step; [:mid] + super; end; end
class PhaseCls
  include SharedStep
  include MidStep
  prepend PreStep
  def step; [:cls] + super; end
end
p PhaseCls.new.step

# 5. CRuby diamond linearization order (M0 stays behind intervening P)
module LinM0; LIN_C = :m0; def lin_m; :m0; end; def lin_chain; [:m0]; end; end
module LinP; LIN_C = :p; def lin_m; :p; end; def lin_chain; [:p] + super; end; end
module LinM1; include LinM0; def lin_chain; [:m1] + super; end; end
class LinCls
  include LinM0
  include LinP
  include LinM1
  def lin_chain; [:cls] + super; end
end
p [LinCls.new.lin_m, LinCls.new.lin_chain, LinCls::LIN_C, LinCls.ancestors.first(4)]

# 6. Conditional def in a diamond-included module alongside an overriding class
module CondMod
  def cm = :m if ENV["SPINEL_TEST_UNSET_VARIABLE"]
end
module CondWrap; include CondMod; end
class CondDiamC
  include CondMod
  include CondWrap
end
class CondDiamD
  include CondMod
  def cm = :d
end
p [(CondDiamC.new.cm rescue :nomethod), CondDiamD.new.cm]

# 7. Mixin DAG layered on top of an unreopened builtin module (Enumerable)
module En0; include Enumerable; def each; yield 1; yield 2; end; end
module En1; include En0; end
module En2; include En0; end
module En3; include En1; include En2; end
module En4; include En1; include En2; end
module En5; include En3; include En4; end
class EnCls; include En5; end
p EnCls.new.map { |x| x * 10 }

# 8. CRuby cursor-advance on duplicate in own includes vs superclass, late reopening, Math + const, Struct subclass
module CurX; def pick; :x; end; def c; [:x]; end; end
module CurY; def pick; :y; end; def c; [:y] + super; end; end
module CurB; include CurY; include CurX; def c; [:b] + super; end; end
class CurC; include CurX; include CurB; def c; [:c] + super; end; end
class CurBase; include CurX; def c; [:base] + super; end; end
class CurChild < CurBase; include CurB; def c; [:child] + super; end; end
module LateM; def lm; :m; end; end
class LateBase; end
class LateChild < LateBase; include LateM; end
lm_before = LateChild.new.lm
class LateBase; include LateM; end
module MathConstA; KA = 99; end
class MathConstCls; include MathConstA; include Math; end
module RetryMix; def tag; :mix; end; end
RetryOpts = Struct.new(:max, :interval) { def sum; max + interval; end }
class RetryCls < RetryOpts; include RetryMix; end
p [CurC.new.pick, CurC.new.c, CurChild.new.pick, lm_before, LateChild.new.lm, MathConstCls::KA, RetryCls.new(3, 4).tag, RetryCls.new(3, 4).sum]

# 9. Nested-mixin undef hides its own include's method, plus dynamic+shared diamond walk
module UndefLeaf; def u_pick; :leaf; end; end
module UndefA; include UndefLeaf; undef u_pick; end
module UndefP; include UndefA; end
class UndefC; include UndefP; end
module DynShared; def ds; :shared; end; end
module DynA; include DynShared; end
module DynB; include DynShared; end
module DynEmpty; end
class DynC
  include DynA
  include DynB
  include DynEmpty if ARGV[0] == "cond"
end
p [(UndefC.new.u_pick rescue :nomethod), DynC.new.ds]

# 10. Late child-module reopen collision, include+prepend+include splice, and multi-arg diamond
module LateModA; def lma; :a; end; end
module LateModB; end
module LateModZ; def lmz; :z; end; end
class LateModC
  include LateModA
  include LateModB
end
module LateModB
  include LateModZ
  include LateModA
end
module PreIncX; def pix; :x; end; end
module PreIncY; def piy; :y; end; end
module PreIncB; include PreIncY; include PreIncX; end
class PreIncC
  include PreIncX
  prepend PreIncX
  include PreIncB
end
module Multi0; def mpick; :m0; end; end
module Multi1; include Multi0; def mpick; :m1; end; end
module Multi2; include Multi0; def mpick; :m2; end; end
class MultiC; include Multi1, Multi2; end
p [LateModC.new.lma, LateModC.new.lmz, LateModC.ancestors.first(4), PreIncC.new.pix, PreIncC.new.piy, PreIncC.ancestors.first(5), MultiC.new.mpick, MultiC.ancestors.first(4)]

# 11. Singleton tail dedup: Module & Class share SgTailM before Child < Base extends SgTailM -> Base.sg_pick wins
module SgTailM; def sg_pick; :m; end; end
class SgTailBase; def self.sg_pick; :base; end; end
class Class; include SgTailM; end
class Module; include SgTailM; end
class SgTailChild < SgTailBase; extend SgTailM; end
p [SgTailChild.sg_pick, SgTailBase.sg_pick]

# 12. Reopened builtin module (Math) including a module ahead of its builtin super target
module MathSuperMix; def sqrt(x); [:mix, x]; end; end
module Math
  include MathSuperMix
  def sqrt(x); [:reopen, super]; end
end
class MathSuperCls; include Math; end
p MathSuperCls.new.sqrt(9)
