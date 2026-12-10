# Unreached operator and protocol methods on an instantiated class must not
# emit empty dispatch switches or install their runtime hooks (which would
# pull sp_poly_cold.o into the binary).
# absent: sp_user_binop_dispatch sp_obj_cmp_dispatch sp_user_eql_dispatch sp_user_aset_dispatch sp_user_coerce_dispatch sp_gen_obj_hash sp_gen_obj_eql sp_obj_eq_dispatch sp_user_binop_hook sp_obj_cmp_hook sp_user_eql_hook sp_obj_hash_hook sp_obj_eq_hook
class Dormant
  def initialize(v)
    @v = v
  end
  def hi
    @v
  end
  def +(other)
    other
  end
  def <=>(other)
    0
  end
  def [](key)
    key
  end
  def []=(key, val)
    val
  end
  def coerce(other)
    [other, self]
  end
  def eql?(other)
    false
  end
  def ==(other)
    false
  end
  def !=(other)
    true
  end
  def hash
    @v
  end
end

puts Dormant.new(42).hi
