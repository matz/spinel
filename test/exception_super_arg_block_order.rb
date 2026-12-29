LOG = []

class EClassSelf < StandardError
  def self.to_proc
    LOG << :self_to_proc
    @value = "after"
    proc {}
  end

  def self.new
    @value = "before"
    e = super(@value, &self)
    LOG << [:after_ivar, @value]
    e
  end
end

class MutTP
  def initialize(cls)
    @cls = cls
  end

  def to_proc
    LOG << :mut_to_proc
    @cls.value = "after"
    proc {}
  end
end

class EObjMut < StandardError
  def self.value=(v)
    @value = v
  end

  def self.new
    @value = "before"
    tp = MutTP.new(self)
    e = super(@value, &tp)
    LOG << [:after_ivar, @value]
    e
  end
end

class Base
  def m(v)
    LOG << [:base, v]
    v
  end
end

class Sub < Base
  def to_proc
    LOG << :inst_to_proc
    @value = "after"
    proc {}
  end

  def m
    @value = "before"
    r = super(@value, &self)
    LOG << [:after_ivar, @value]
    r
  end
end

class TP
  def to_proc
    LOG << :tp
    proc {}
  end
end

class ELocalWriteTP < StandardError
  def self.new
    x = "before"
    e = super(x, &(LOG << :blk_expr; x = "after"; TP.new))
    LOG << [:after_x, x]
    e
  end
end

class EConstProc < StandardError
  def self.new
    super(MissingMessage, &(LOG << :blk_proc; proc {}))
  end
end

class EConstNil < StandardError
  def self.new
    super(MissingMessage, &(LOG << :blk_nil; nil))
  end
end

class EConstBad < StandardError
  def self.new
    super(MissingMessage, &(LOG << :blk_bad; 123))
  end
end

class EKeyPosConst < KeyError
  def self.new
    super(MissingMessage, key: (LOG << :kw; :k), &(LOG << :blk_kw; proc {}))
  end
end

class EKeyValConst < KeyError
  def self.new
    super("ok", key: MissingMessage, &(LOG << :blk_kw2; proc {}))
  end
end

LOG.clear
e = EClassSelf.new
p [:class_self, e.message, LOG.dup]

LOG.clear
e = EObjMut.new
p [:obj_mut, e.message, LOG.dup]

LOG.clear
r = Sub.new.m
p [:inst_sub, r, LOG.dup]

LOG.clear
e = ELocalWriteTP.new
p [:local_write_tp, e.message, LOG.dup]

[EConstProc, EConstNil, EConstBad, EKeyPosConst, EKeyValConst].each do |cls|
  LOG.clear
  begin
    e = cls.new
    p [cls.name, :ok, e.message, LOG.dup]
  rescue Exception => ex
    p [cls.name, ex.class, ex.message, LOG.dup]
  end
end
