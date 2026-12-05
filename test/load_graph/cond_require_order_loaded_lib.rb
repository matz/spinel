class CondOrderMM
  def loaded_mm = :real_loaded
end
class CondOrderPriv
  private def loaded_priv = 99
end
class CondOrderCap
  def loaded_cap(x) = x + 2
end
