# frozen_string_literal: true
require "tmpdir"

module P
  X = :from_prepend
  Y = :p_y
  Z = :p_z
end

module I
  Y = :i_y
  Z = :i_z
end

class Base
  X = :base_x
  Y = :base_y
  Z = :base_z
end

class C < Base
  include I
  prepend P
  X = :from_c
end

p own_vs_prepend: [C::X, C.const_get(:X), C.const_get(:X, false), C::Y, C::Z]

# A module that a superclass prepends comes before the superclass's own
# constant for a read from a subclass
module P1
  X = :p1_x
  Y = :p1_y
end
module P2
  X = :p2_x
end
class Base2
  prepend P1
  X = :base2_x
  Y = :base2_y
end
class Sub2 < Base2
  prepend P2
end
p super_prepend: [Base2::X, Base2::Y, Sub2::X, Sub2::Y]

# Private constant visibility respects own-before-prepend order
module PPriv
  X = :p_priv
  private_constant :X
end
class CShadow
  prepend PPriv
  X = :c_public
end
p shadow_priv: CShadow::X

module PPub
  X = :p_pub
end
class COwnPriv
  prepend PPub
  X = :c_priv
  private_constant :X
end
begin
  p COwnPriv::X
rescue NameError => e
  p own_priv: [e.class, e.message]
end

# const_source_location: a class or module comes before the modules that it
# prepends, for the receiver and for each ancestor
module LocP
  X = :loc_p
  Y = :loc_p_y
end
class LocC
  prepend LocP
  X = :loc_c
end
class LocD < LocC; end
module LocMP
  Z = :loc_mp
end
module LocN
  prepend LocMP
  Z = :loc_n
end
class LocK
  include LocN
end
p source_lines: [LocC.const_source_location(:X, true).last, LocC.const_source_location(:X).last,
                 LocC.const_source_location(:X, false).last, LocD.const_source_location(:X).last,
                 LocC.const_source_location(:Y).last, LocC.const_source_location(:Y, false),
                 LocK.const_source_location(:Z).last, LocN.const_source_location(:Z).last]
p subclass_read: [LocD::X, LocK::Z]

# A builtin class of Object or of Thread comes before a module that Object
# or Thread prepends
module ObjP
  String = :objp_string
  Comparable = :objp_cmp
  OnlyP = :objp_only
end
Object.prepend(ObjP)
module ThrP
  Queue = :thrp_queue
end
Thread.prepend(ThrP)
class InClass
  def self.read = [String, Comparable]
end
p builtin_own: [String, Comparable, Object::String, Object.const_get(:Comparable), OnlyP,
                Thread::Queue, Thread.const_get(:Queue), Encoding::UTF_8]
p builtin_class_body: InClass.read
p builtin_location: [Object.const_source_location(:String), Object.const_source_location(:Comparable)]

# A prepended module with a private constant of the same name as a builtin
# constant does not hide Object::Array, Thread::Queue or Encoding::UTF_8, and
# Encoding.const_source_location(:UTF_8) does not point to the prepended module
module ObjPrivP
  Array = :objpriv_array
  private_constant :Array
end
Object.prepend(ObjPrivP)
module ThrPrivP
  Queue = :thrpriv_queue
  private_constant :Queue
end
Thread.prepend(ThrPrivP)
module EncPrivP
  UTF_8 = :encpriv_utf8
  private_constant :UTF_8
end
Encoding.prepend(EncPrivP)
p builtin_priv_prepend: [Object::Array, Thread::Queue, Encoding::UTF_8]
enc_loc = Encoding.const_source_location(:UTF_8)
p builtin_priv_loc: [Object.const_source_location(:Array), !enc_loc.nil?, enc_loc.first != __FILE__]

# Prepend private constant + autoload that does not define C::X:
# C::X raises NameError after autoload fallback, while const_get returns the
# private constant and defined? reflects the post-autoload visibility.
Dir.mktmpdir do |dir|
  noop1 = File.join(dir, "noop1.rb")
  noop2 = File.join(dir, "noop2.rb")
  noop3 = File.join(dir, "noop3.rb")
  enc_auto = File.join(dir, "enc_auto.rb")
  File.write(noop1, "# defines nothing\n")
  File.write(noop2, "# defines nothing\n")
  File.write(noop3, "# defines nothing\n")
  File.write(enc_auto, "Encoding::ISO_8859_2\n")

  module PAutoPriv
    X = :p_auto_priv
    private_constant :X
  end
  class CAutoPriv
    prepend PAutoPriv
  end
  CAutoPriv.autoload(:X, noop1)
  p auto_priv_def_before: defined?(CAutoPriv::X)
  begin
    CAutoPriv::X
  rescue NameError => e
    p auto_priv_err: [e.class, e.message]
  end
  p auto_priv_def_after: defined?(CAutoPriv::X)
  p auto_priv_const_get: CAutoPriv.const_get(:X)

  class CAutoPrivCM
    prepend PAutoPriv
    def self.const_missing(n) = [:cm_missed, n]
  end
  CAutoPrivCM.autoload(:X, noop2)
  p auto_priv_cm: CAutoPrivCM::X

  class CAutoPrivOr
    prepend PAutoPriv
  end
  CAutoPrivOr.autoload(:X, noop3)
  begin
    CAutoPrivOr::X ||= :fb
  rescue NameError => e
    p auto_priv_or_err: [e.class, e.message]
  end

  # Encoding autoload reading the encoding constant during load does not stamp
  # the autoload file onto Encoding.const_source_location
  Encoding.autoload(:ISO_8859_2, enc_auto)
  v_enc = Encoding::ISO_8859_2
  loc_enc = Encoding.const_source_location(:ISO_8859_2)
  p enc_autoload_loc: [v_enc.name, !loc_enc.nil?, loc_enc.first != enc_auto]

  # Compound writes (||=, &&=, +=) with noop autoload falling back to private
  # prepended constant dispatch const_missing once
  noop_or1 = File.join(dir, "noop_or1.rb"); File.write(noop_or1, "# noop\n")
  noop_or2 = File.join(dir, "noop_or2.rb"); File.write(noop_or2, "# noop\n")
  noop_and = File.join(dir, "noop_and.rb"); File.write(noop_and, "# noop\n")
  noop_plus = File.join(dir, "noop_plus.rb"); File.write(noop_plus, "# noop\n")

  class CAutoCMOr
    prepend PAutoPriv
    @calls = 0
    class << self; attr_reader :calls; end
    def self.const_missing(_n)
      @calls += 1
      nil
    end
  end
  CAutoCMOr.autoload(:X, noop_or1)
  r_or = (CAutoCMOr::X ||= :fb_cm)
  p auto_cm_or: [r_or, CAutoCMOr.calls, CAutoCMOr::X]

  class CAutoCMOrT
    prepend PAutoPriv
    @calls = 0
    class << self; attr_reader :calls; end
    def self.const_missing(_n)
      @calls += 1
      :from_cm
    end
  end
  CAutoCMOrT.autoload(:X, noop_or2)
  r_ort = (CAutoCMOrT::X ||= :fb_unused)
  p auto_cm_ort: [r_ort, CAutoCMOrT.calls]

  class CAutoCMAnd
    prepend PAutoPriv
    @calls = 0
    class << self; attr_reader :calls; end
    def self.const_missing(_n)
      @calls += 1
      :truthy_cm
    end
  end
  CAutoCMAnd.autoload(:X, noop_and)
  r_and = (CAutoCMAnd::X &&= :updated_cm)
  p auto_cm_and: [r_and, CAutoCMAnd.calls, CAutoCMAnd::X]

  class CAutoCMPlus
    prepend PAutoPriv
    @calls = 0
    class << self; attr_reader :calls; end
    def self.const_missing(_n)
      @calls += 1
      10
    end
  end
  CAutoCMPlus.autoload(:X, noop_plus)
  r_plus = (CAutoCMPlus::X += 5)
  p auto_cm_plus: [r_plus, CAutoCMPlus.calls, CAutoCMPlus::X]

  # Nested raising const_missing restores fx_const_private_ref for outer super
  class CInnerBoom
    prepend PAutoPriv
    def self.const_missing(_n) = raise("inner boom")
  end
  class COuterSuper
    prepend PAutoPriv
    def self.const_missing(_n)
      begin
        CInnerBoom::X
      rescue RuntimeError
      end
      super
    end
  end
  begin
    COuterSuper::X
  rescue NameError => e
    p nested_cm_super: [e.class, e.message]
  end

  # Interleaved Fibers yielding inside const_missing keep private-ref per fiber
  class CFibA
    prepend PAutoPriv
    @do_yield = true
    class << self; attr_accessor :do_yield; end
    def self.const_missing(_n)
      Fiber.yield :a_in_cm if @do_yield
      super
    end
  end
  class CFibB
    prepend PAutoPriv
    def self.const_missing(_n)
      Fiber.yield :b_in_cm
      :b_done
    end
  end
  fa = Fiber.new do
    begin
      CFibA::X
    rescue NameError => e
      [e.class, e.message]
    end
  end
  fb = Fiber.new { CFibB::X }
  r1 = fa.resume
  r2 = fb.resume
  r3 = fa.resume
  r4 = fb.resume
  CFibA.do_yield = false
  r5 = begin
    CFibA.const_missing(:X)
  rescue NameError => e
    [e.class, e.message]
  end
  p fiber_cm_interleave: [r1, r2, r3, r4, r5]

  # Fiber.new captures private-constant marker at creation: both immediate
  # and delayed resumption raise private constant, while a Fiber created
  # outside const_missing does not inherit the caller's marker.
  class CFibSuper
    prepend PAutoPriv
    @mode = :immediate
    class << self; attr_accessor :mode, :outer_fib; end
    def self.const_missing(n)
      case @mode
      when :immediate
        Fiber.new { super(n) }.resume
      when :delayed
        Fiber.new { super(n) }
      when :resume_outer
        @outer_fib.resume
      end
    end
  end
  CFibSuper.outer_fib = Fiber.new { CFibA.const_missing(:X) }
  CFibSuper.mode = :resume_outer
  ext = begin
    CFibSuper::X
  rescue NameError => e
    [e.class, e.message]
  end
  CFibSuper.mode = :immediate
  imm = begin
    CFibSuper::X
  rescue NameError => e
    [e.class, e.message]
  end
  CFibSuper.mode = :delayed
  delayed_fib = CFibSuper::X
  del = begin
    delayed_fib.resume
  rescue NameError => e
    [e.class, e.message]
  end
  p fiber_cm_capture: [imm, del, ext]
end

# Frozen Encoding still resolves builtin encoding constants, preserves
# UNICODE_VERSION object identity, and keeps user writes raising FrozenError.
Encoding.freeze
uv1 = Encoding::UNICODE_VERSION
uv2 = Encoding::UNICODE_VERSION
p frozen_enc_read: [Encoding::UTF_8.name, Encoding::ISO_8859_1.name, Encoding.const_get(:US_ASCII).name]
p frozen_enc_uv_id: [uv1.is_a?(String), uv1.frozen?, uv1.equal?(uv2)]
loc_f = Encoding.const_source_location(:ISO_8859_1)
p frozen_enc_loc: [!loc_f.nil?, loc_f.first != __FILE__]
begin
  Encoding.const_set(:FROZEN_USER_CONST, 1)
rescue FrozenError => e
  p frozen_enc_set: [e.class, e.message]
end
