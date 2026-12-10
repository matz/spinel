# Module singleton methods are gated like class singleton methods: an untyped
# `h["a"]` call does not reach an unreferenced module's `self.[]` or an
# uncalled `self.[]` on a module whose other singleton method was called,
# while value-passed modules, module_function, extend, singleton aliases, body
# calls, and self-escaping singleton methods still work.
# absent: sp_UnusedMod_s__lb_rb sp_UsedOnlyOne_s__lb_rb sp_UnusedMod_unused_inst
# present: sp_UsedOnlyOne_s_ping sp_ValMod_s__lb_rb sp_MfMod_s_mf_val sp_AliasMod_s_real_op sp_BodyMod_s_init_val sp_SelfEscapeMod_s_secret sp_ExtHost_s_ext_val
module UnusedMod
  def self.[](x)
    x * 1000
  end

  def unused_inst
    999
  end
end

module UsedOnlyOne
  def self.ping(x)
    x + 1
  end

  def self.[](x)
    x * 99
  end
end

module ValMod
  def self.[](x)
    x * 10
  end
end

module MfMod
  def mf_val(x)
    x + 100
  end
  module_function :mf_val
end

class MfUser
  include MfMod

  def call_mf(x)
    mf_val(x)
  end
end

module ExtMod
  def ext_val(x)
    x * 2
  end
end

class ExtHost
  extend ExtMod
end

module AliasMod
  def self.real_op(x)
    x + 5
  end

  class << self
    alias_method :short_op, :real_op
  end
end

module BodyMod
  def self.init_val
    77
  end

  INIT = init_val
end

module SelfEscapeMod
  def self.me
    itself
  end

  def self.secret
    99
  end
end

def lookup(h)
  h["a"]
end

p lookup({ "a" => 1 })
p UsedOnlyOne.ping(4)
m = ValMod
p m[3]
p MfMod.mf_val(2)
p MfUser.new.call_mf(3)
p ExtHost.ext_val(7)
p AliasMod.short_op(3)
p BodyMod::INIT
p SelfEscapeMod.me.secret
