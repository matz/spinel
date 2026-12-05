class CondOverBase
  def self.cm = :a_base
end
class CondOverSub < CondOverBase
  def m = :a_sub
  def self.cm = :a_sub
end
class CondOverBranch
  def pick = :a
end
