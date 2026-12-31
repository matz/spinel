class LoadedLate
  if Object::LateCfg::LATE_ON
    def m = :yes
  else
    def m = :no
  end
  if LateCfg::LATE_ON
    def n = :yes
  else
    def n = :no
  end
end
