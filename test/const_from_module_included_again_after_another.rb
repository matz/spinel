# A second include of a module the class already includes changes nothing:
# a bare constant read finds the module included between the two first,
# also when that module sets the constant under a condition.

module Ca
  Y = :a
  Z = :za
end
module Cb
  if ARGV.empty? then Y = :b end
  Z = :zb
end
class D
  include Ca
  include Cb
  include Ca
  def y = Y
  def z = Z
end
p D.new.y, D.new.z
p D.ancestors.take(3)

class E
  include Cb
  include Ca
  include Cb
  def y = Y
end
p E.new.y

# a prepend of a module an include mixed in moves it ahead
module PrepA; Y = :a if ARGV.empty?; end
module PrepB; Y = :b; end
class PrepE; include PrepA; prepend PrepB; prepend PrepA; def y = Y; end
p PrepE.new.y
