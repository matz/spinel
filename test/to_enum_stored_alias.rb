# a program's alias or alias_method of enum_for or to_enum, stored in a
# local and then walked with a block, runs that method
class D
  def custom(name) = [7]
  alias enum_for custom
  alias_method :to_enum, :custom
end
i = D.new.enum_for(:map)
i.each { |x| p x }
j = D.new.to_enum(:reject)
j.each { |x| p x }
