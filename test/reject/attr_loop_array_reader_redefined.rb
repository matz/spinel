# A reopened Array whose `map` of its own changes the receiver: a read of the
# table through it is no read that leaves the table as it is, so the loop
# over the table is left as written, an attr_accessor with a name no literal
# spells: refused. (The builtin readers leave the Array as it is; one the
# program gives Array may not.)
class Array
  def map
    clear
    [:override]
  end
end
class Config
  A = %i[a]
  A.map { |v| v }
  A.each { |v| attr_accessor v }
  p instance_methods(false).sort
end
