LOG = []

class MsgObj
  def initialize(label)
    @label = label
  end
  def to_s
    LOG << :"to_s_#{@label}"
    "msg:#{@label}"
  end
end

class GoodTP
  def to_proc
    LOG << :good_to_proc
    proc {}
  end
end

class BadTP
  def to_proc
    LOG << :bad_to_proc
    42
  end
end

def mk_arg(label)
  LOG << :"arg_#{label}"
  MsgObj.new(label)
end

def mk_proc(tag)
  LOG << :"mk_proc_#{tag}"
  proc {}
end

def mk_nil(tag)
  LOG << :"mk_nil_#{tag}"
  nil
end

def mk_bad(tag)
  LOG << :"mk_bad_#{tag}"
  123
end

class EBlock < StandardError
  def self.new(mode)
    case mode
    when :proc
      super(mk_arg(:p), &mk_proc(:p))
    when :nil
      super(mk_arg(:n), &mk_nil(:n))
    when :bad_call
      super(mk_arg(:bc), &mk_bad(:bc))
    when :bad_lvar
      b = 123
      super(mk_arg(:bl), &b)
    when :extra_bad
      super(mk_arg(:e1), mk_arg(:e2), &mk_bad(:eb))
    when :extra_good
      super(mk_arg(:g1), mk_arg(:g2), &mk_proc(:eg))
    when :good_tp
      super(mk_arg(:gt), &GoodTP.new)
    when :bad_tp
      super(mk_arg(:bt), &BadTP.new)
    when :rebind
      x = "before"
      e = super(x, &(LOG << :rebind_blk; x = "after"; proc {}))
      LOG << :"after_x_#{x}"
      e
    when :zero
      super(&mk_proc(:z))
    when :sym
      super("sym_ok", &(LOG << :sym_blk; :to_s))
    end
  end
end

class EPolyBlk < StandardError
  def self.new(v)
    super(mk_arg(:poly), &v)
  end
end

class EFwd < StandardError
  def self.new(m, &blk)
    super(m, &blk)
  end
end

class EReassignBlk < StandardError
  def self.new(m, &blk)
    blk = 123
    super(m, &blk)
  end
end

class EDirect < StandardError
end

class EKeySub < KeyError
  def self.new(m, k)
    super(m, key: k, &mk_proc(:key))
  end
end

class EWithIvar < StandardError
  attr_accessor :tag
  def self.new(m)
    e = super(m, &mk_proc(:iv))
    e.tag = "tagged"
    e
  end
end

[:proc, :nil, :bad_call, :bad_lvar, :extra_bad, :extra_good, :good_tp, :bad_tp, :rebind, :zero, :sym].each do |m|
  LOG.clear
  begin
    e = EBlock.new(m)
    p [m, :ok, e.class, e.message, LOG.dup]
  rescue Exception => ex
    p [m, ex.class, ex.message, LOG.dup]
  end
end

[GoodTP.new, BadTP.new, nil, proc {}, 99].each_with_index do |v, i|
  LOG.clear
  begin
    e = EPolyBlk.new(v)
    p [:poly, i, :ok, e.message, LOG.dup]
  rescue Exception => ex
    p [:poly, i, ex.class, ex.message, LOG.dup]
  end
end

LOG.clear
p [:fwd, EFwd.new("hi") { }.message, EFwd.new("hi2").message]

begin
  EReassignBlk.new("hi") { }
rescue Exception => ex
  p [:reassign_blk, ex.class, ex.message]
end

LOG.clear
e1 = EDirect.new(mk_arg(:d1), &mk_proc(:d1))
p [:direct_proc, e1.message, LOG.dup]
LOG.clear
e2 = EDirect.new(mk_arg(:d2), &mk_nil(:d2))
p [:direct_nil, e2.message, LOG.dup]
LOG.clear
begin
  EDirect.new(mk_arg(:d3), &mk_bad(:d3))
rescue Exception => ex
  p [:direct_bad, ex.class, ex.message, LOG.dup]
end

LOG.clear
ek = EKeySub.new("kmsg", :mykey)
p [:keysub, ek.message, ek.key, LOG.dup]

LOG.clear
ei = EWithIvar.new("imsg")
p [:ivar, ei.message, ei.tag, LOG.dup]

class ECustom < StandardError
  def self.new
    super("from_self_new")
  end
end

class ESub < ECustom
end

class EArgs < StandardError
  def self.new(x)
    super("arg:#{x}")
  end
end

class EYield < StandardError
  def self.new
    super(yield)
  end
end

class ERetInt < StandardError
  def self.new
    777
  end
end

class ERetNil < StandardError
  def self.new
    nil
  end
end

class EPlain < StandardError
end

AliasECustom = ECustom

module MyMod
end

def cond_safe_custom(flag)
  k = ECustom if flag
  k&.new
end

def cond_call_custom(flag)
  k = ECustom if flag
  k.new
end

def cond_safe_args(flag, x)
  k = EArgs if flag
  k&.new(x)
end

def cond_safe_yield(flag)
  k = EYield if flag
  k&.new { "from_yield" }
end

def cond_safe_int(flag)
  k = ERetInt if flag
  k&.new
end

def cond_safe_nil(flag)
  k = ERetNil if flag
  k&.new
end

def cond_safe_plain(flag)
  k = EPlain if flag
  k&.new("plain_msg")
end

def cond_safe_sub(flag)
  k = ESub if flag
  k&.new
end

def cond_safe_mod(flag)
  k = MyMod if flag
  k&.new
end

def dyn_build(c)
  c.new
end

k_uncond = ECustom
p [:uncond, k_uncond.new.class, k_uncond.new.message]
p [:const_alias, AliasECustom.new.class, AliasECustom.new.message]
p [:cond_safe_true, cond_safe_custom(true).class, cond_safe_custom(true).message]
p [:cond_safe_false, cond_safe_custom(false)]
p [:cond_call_true, cond_call_custom(true).class, cond_call_custom(true).message]
begin
  cond_call_custom(false)
rescue Exception => ex
  p [:cond_call_false, ex.class]
end
p [:cond_args_true, cond_safe_args(true, "hello").message]
p [:cond_args_false, cond_safe_args(false, "hello")]
p [:cond_yield_true, cond_safe_yield(true).class, cond_safe_yield(true).message]
p [:cond_yield_false, cond_safe_yield(false)]
p [:cond_int, cond_safe_int(true), cond_safe_int(false)]
p [:cond_nil, cond_safe_nil(true), cond_safe_nil(false)]
p [:cond_plain, cond_safe_plain(true).class, cond_safe_plain(true).message, cond_safe_plain(false)]
p [:cond_sub, cond_safe_sub(true).class, cond_safe_sub(true).message, cond_safe_sub(false)]
begin
  cond_safe_mod(true)
rescue Exception => ex
  p [:cond_mod_true, ex.class]
end
p [:cond_mod_false, cond_safe_mod(false)]
p [:dyn_arr, [ECustom, ESub, EPlain].map { |c| [c.new.class, c.new.message] }]
p [:dyn_param, dyn_build(ECustom).message, dyn_build(ESub).class, dyn_build(EPlain).message]
