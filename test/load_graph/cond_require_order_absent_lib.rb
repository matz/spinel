class CondOrderFirst
  def m = :from_lib
end
class CondOrderEarly
  def m = :early_lib
end
class CondOrderMM
  def absent_mm = :real_absent
end
class CondOrderPriv
  private def absent_priv = 42
end
class CondOrderCap
  def absent_cap(x) = x + 1
end
