# Pure builtin class-body declarations (visibility, attr_*, alias_method,
# undef_method, remove_method, *_constant, *_class_method) in an unreferenced
# subclass must not open its class side, so calling Base.new does not pull
# Sub's instance or singleton methods into the build.
# absent: sp_Sub_initialize sp_Sub_work sp_Sub_secret sp_Sub_x sp_Sub_s_cmeth
# present: sp_Base_initialize sp_Base_work
class Base
  def self.make
    new(10)
  end

  def initialize(v)
    @v = v
  end

  def work
    @v + 1
  end

  def obsolete
    99
  end
end

class Sub < Base
  TAG = 1
  private_constant :TAG

  attr_reader :x
  attr_writer :y
  attr_accessor :z
  attr :w

  def initialize(v)
    super
    @x = v * 2
    @y = 0
    @z = 0
    @w = 0
  end

  def work
    secret + @x
  end

  alias_method :work_alias, :work
  undef_method :obsolete

  def temp
    0
  end
  remove_method :temp

  def self.cmeth
    42
  end
  private_class_method :cmeth

  class << self
    private
    attr_reader :cx
    alias_method :cmeth2, :cmeth
  end

  protected

  def prot_helper
    @v
  end

  public

  def pub_helper
    @v
  end

  private

  def secret
    @v * 7
  end

  private def secret2
    @v * 9
  end
end

puts Base.new(5).work
puts Base.make.work
