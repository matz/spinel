# A reopened Array whose `map` of its own changes the receiver: the
# define_method loop over the table after it is left as written, a
# define_method of a name no literal spells: refused. (CRuby defines
# nothing: the table is empty by the loop.)
class Array
  def map
    clear
    [:override]
  end
end
class Config
  A = %i[a]
  A.map { |v| v }
  A.each { |v| define_method(v) { 1 } }
  p instance_methods(false).sort
end
