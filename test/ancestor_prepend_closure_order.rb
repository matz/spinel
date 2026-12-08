# Ancestor closure preserves relative order between builtin and user prepends,
# keeps sibling prepend timestamps isolated, and avoids reordering existing
# unguarded ancestors across an inactive guarded mixin path.

module OrdP; end
module OrdM
  prepend OrdP
  prepend Comparable
end
class OrdK
  def self.go
    OrdK.include(OrdM)
  end
end
OrdK.go
p OrdK.ancestors.take(4)

module SibP; end
module SibQ; end
module SibM
  prepend SibQ
  prepend SibP
end
class SibSuper; end
class SibK < SibSuper
  include SibP
end
class SibSuper
  include SibQ
end
$sib_flag = true
class SibK
  include SibM if $sib_flag
end
p SibK.ancestors.take(6)

module GrdN; end
module GrdB; end
module GrdP
  include GrdN
end
module GrdM
  prepend GrdP
end
$grd_false = false
class GrdKFalse
  include GrdN
  include GrdB
  include GrdM if $grd_false
end
p GrdKFalse.ancestors.take(3)

$grd_true = true
class GrdKTrue
  include GrdB
  include GrdM if $grd_true
end
p GrdKTrue.ancestors.take(5)

class GrdKBoth
  include GrdN
  include GrdB
  include GrdM if $grd_true
end
p GrdKBoth.ancestors.take(6)

module MatP; end
module MatX; end
module MatM
  prepend MatP
end
$ma1 = true; $mb1 = false
class MatK1
  include MatP
  include MatX if $ma1
  include MatM if $mb1
end
p MatK1.ancestors.take_while { |c| c != Object }

$ma2 = true; $mb2 = true
class MatK2
  include MatP
  include MatX if $ma2
  include MatM if $mb2
end
p MatK2.ancestors.take_while { |c| c != Object }

$ma3 = false; $mb3 = true
class MatK3
  include MatP
  include MatX if $ma3
  include MatM if $mb3
end
p MatK3.ancestors.take_while { |c| c != Object }

# Inactive guarded include must not reserve an ancestor position for a later include.
module ResX; end
module ResY; end
module ResM
  include ResX
end
$res_false = false
class ResKFalse
  include ResM if $res_false
  include ResY
  include ResX
end
$res_true = true
class ResKTrue
  include ResM if $res_true
  include ResY
  include ResX
end
p ResKFalse.ancestors.take_while { |c| c != Object }
p ResKTrue.ancestors.take_while { |c| c != Object }

# Nested module reopen after an includer already merged its parent module.
module NestX; end
module NestA; end
module NestN
  include NestX
end
module NestM
  include NestA
  include NestN
end
class NestC
  include NestM
end
module NestN
  include NestA
end
p NestC.ancestors.take_while { |c| c != Object }

# Late module reopen runs after intervening includes on the receiver.
module LateRX; end
module LateRA; end
module LateRB
  include LateRX
end
class LateRK
  include LateRA
  include LateRB
end
module LateRA
  include LateRX
end
p LateRK.ancestors.take_while { |c| c != Object }

# Conditional descendant of a prepend must not suppress an unconditional include when inactive.
module CPrepX; end
$cprep_false = false
module CPrepPFalse
  include CPrepX if $cprep_false
end
class CPrepKFalse
  prepend CPrepPFalse
  include CPrepX
end
$cprep_true = true
module CPrepPTrue
  include CPrepX if $cprep_true
end
class CPrepKTrue
  prepend CPrepPTrue
  include CPrepX
end
p CPrepKFalse.ancestors.take_while { |c| c != Object }
p CPrepKTrue.ancestors.take_while { |c| c != Object }

# Conditional include followed by late reopen of the conditionally-included module.
module CLateX; end
module CLateB
  include CLateX
end
module CLateAF; end
$clate_f = false
class CLateKF
  include CLateAF if $clate_f
  include CLateB
end
module CLateAF
  include CLateX
end
module CLateAT; end
$clate_t = true
class CLateKT
  include CLateAT if $clate_t
  include CLateB
end
module CLateAT
  include CLateX
end
p CLateKF.ancestors.take_while { |c| c != Object }
p CLateKT.ancestors.take_while { |c| c != Object }

# Inactive guarded ancestor inside an included module must not advance the cursor.
module CurGX; end
module CurGY; end
module CurGZ; end
$curg_f = false
module CurGMF
  include CurGZ
  include CurGX if $curg_f
end
class CurGKF
  include CurGX
  include CurGY
  include CurGMF
end
$curg_t = true
module CurGMT
  include CurGZ
  include CurGX if $curg_t
end
class CurGKT
  include CurGX
  include CurGY
  include CurGMT
end
p CurGKF.ancestors.take_while { |c| c != Object }
p CurGKT.ancestors.take_while { |c| c != Object }

# Guarded child include + superclass include + later unconditional child include.
module SupGX; end
module SupGM
  prepend SupGX
end
$supg_f = false
class SupGParF; end
class SupGChF < SupGParF
  include SupGM if $supg_f
end
class SupGParF
  include SupGX
end
class SupGChF
  include SupGX
end
$supg_t = true
class SupGParT; end
class SupGChT < SupGParT
  include SupGM if $supg_t
end
class SupGParT
  include SupGX
end
class SupGChT
  include SupGX
end
p SupGChF.ancestors.take_while { |c| c != Object }
p SupGChT.ancestors.take_while { |c| c != Object }

# Late prepend + late include on a previously-included empty module.
module LatePX; end
module LatePN; end
class LatePC
  include LatePN
end
module LatePN
  prepend Comparable
  include LatePX
end
p LatePC.ancestors.take_while { |c| c != Object }

# Builtin module deduplication across prepend and include.
class BiPrepInc
  prepend Comparable
  include Comparable
end
class BiIncOnly
  include Comparable
end
p BiPrepInc.ancestors.take_while { |c| c != Object }
p BiIncOnly.ancestors.take_while { |c| c != Object }

# Prepend chain must reflect what existed at the include site, not a later reopen.
module LatePrepX; end
module LatePrepP; end
class LatePrepK
  prepend LatePrepP
  include LatePrepX
end
module LatePrepP
  include LatePrepX
end
module EarlyPrepP
  include LatePrepX
end
class EarlyPrepK
  prepend EarlyPrepP
  include LatePrepX
end
p LatePrepK.ancestors.take_while { |c| c != Object }
p EarlyPrepK.ancestors.take_while { |c| c != Object }

# Runtime subclasses of a base class with a guarded include keep direct includes.
module RtBaseG; end
module RtSubL; end
$rt_g = true
class RtGuardedBase
  include RtBaseG if $rt_g
end
def make_rt_guarded
  Class.new(RtGuardedBase) { include RtSubL }
end
rt1 = make_rt_guarded
rt2 = make_rt_guarded
p [rt1.ancestors.take_while { |c| c != Object }.map { |c| c == rt1 ? :rt1 : c },
   rt1.include?(RtSubL), rt1.include?(RtBaseG),
   rt1.new.is_a?(RtSubL), rt1.new.is_a?(RtBaseG), rt1 == rt2]

class RtPlainBase; end
def make_rt_plain
  Class.new(RtPlainBase) { include RtSubL }
end
rtp = make_rt_plain
p [rtp.ancestors.take_while { |c| c != Object }.map { |c| c == rtp ? :rtp : c },
   rtp.include?(RtSubL), rtp.new.is_a?(RtSubL)]

# Builtin reopenings must see superclass mixins in chronological order (both directions).
module BiSupX1; end
module BiSupG; end
$bisup_g = true
module BiSupN
  include BiSupG if $bisup_g
end
class Object
  include BiSupX1
end
class String
  include BiSupX1
  include BiSupN
end
p String.ancestors.select { |c| [String, BiSupX1, BiSupN, BiSupG, Object].include?(c) }

module BiSupX2; end
class Array
  include BiSupX2
  include BiSupN
end
class Object
  include BiSupX2
end
p Array.ancestors.select { |c| [Array, BiSupX2, BiSupN, BiSupG, Object].include?(c) }

# Superclass include must suppress child's duplicate include before later cursor merges.
module R1X; end
module R1Y; end
module R1W; end
module R1M
  include R1W
  include R1X
end
class R1Par
  include R1X
end
class R1Ch < R1Par
  include R1X
  include R1Y
  include R1M
end
p R1Ch.ancestors.take_while { |c| c != Object }

# Module's own prepend must suppress a duplicate include when computing cursor order for includers.
module R2X; end
module R2Y; end
module R2W; end
module R2M
  include R2W
  include R2X
end
module R2P
  prepend R2X
  include R2X
  include R2Y
  include R2M
end
class R2K
  include R2P
end
p R2P.ancestors
p R2K.ancestors.take_while { |c| c != Object }

# Including a module after a nested module's late reopen must preserve the module's existing chain.
module R3X; end
module R3A; end
module R3N
  include R3X
end
module R3M
  include R3A
  include R3N
end
module R3N
  include R3A
end
class R3C
  include R3M
end
p R3M.ancestors
p R3C.ancestors.take_while { |c| c != Object }

# Subclass include sees modules chronologically prepended onto a superclass's prepended module.
module R4X; end
module R4P; end
class R4Par
  prepend R4P
end
module R4P
  prepend R4X
end
class R4Ch < R4Par
  include R4X
end
p R4Ch.ancestors.take_while { |c| c != Object }

module R4X2; end
module R4P2; end
class R4Par2
  prepend R4P2
end
class R4Ch2 < R4Par2
  include R4X2
end
module R4P2
  prepend R4X2
end
p R4Ch2.ancestors.take_while { |c| c != Object }

# Prepending to a reopened module that already had prepends duplicates the new
# prepend after the module's origin in existing includers (static and guarded),
# while an initially unprepended module inserts only before the module.
module PrA; end
module PrB; end
module PrD; end
module PrY; end
module PrM
  prepend PrA
end
class PrC
  include PrM
end
module PrM
  prepend PrB
end
p PrM.ancestors
p PrC.ancestors.take_while { |c| c != Object }

module PrB2; end
module PrM2
  prepend PrA
end
class PrC2
  include PrM2
end
module PrM2
  prepend PrB2
  prepend PrD
end
module PrB2
  include PrY
end
p PrC2.ancestors.take_while { |c| c != Object }

module PrEmptyM; end
class PrEmptyC
  include PrEmptyM
end
module PrEmptyM
  prepend PrB
end
p PrEmptyC.ancestors.take_while { |c| c != Object }

module PrPrepM
  prepend PrA
end
class PrPrepC
  prepend PrPrepM
end
module PrPrepM
  prepend PrB
end
p PrPrepC.ancestors.take_while { |c| c != Object }

$pr_g = true
module PrGM
  prepend PrA
end
class PrGC
  include PrGM if $pr_g
end
module PrGM
  prepend PrB
end
p PrGC.ancestors.take_while { |c| c != Object }

# Method-body include respects actual runtime execution order relative to
# superclass includes and sibling method-body includes.
module DynX; end
module DynY; end
class DynPar1; end
class DynCh1 < DynPar1
  def self.go
    DynCh1.include(DynX)
  end
end
DynCh1.go
class DynPar1
  include DynX
end
p DynCh1.ancestors.take_while { |c| c != Object }

class DynPar2; end
class DynCh2 < DynPar2
  def self.go
    DynCh2.include(DynX)
  end
end
class DynPar2
  include DynX
end
DynCh2.go
p DynCh2.ancestors.take_while { |c| c != Object }

class DynPar3; end
class DynCh3 < DynPar3
  def self.go
    DynCh3.include(DynX)
  end
end
$dyn_f = false
$dyn_t = true
DynCh3.go if $dyn_f
class DynPar3
  include DynX
end
DynCh3.go
p DynCh3.ancestors.take_while { |c| c != Object }

class DynPar4; end
class DynCh4 < DynPar4
  def self.go
    DynCh4.include(DynX)
  end
end
DynCh4.go if $dyn_t
class DynPar4
  include DynX
end
DynCh4.go if $dyn_f
p DynCh4.ancestors.take_while { |c| c != Object }
