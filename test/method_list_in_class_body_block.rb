# A receiverless own method list or method_defined? in the block of a
# builtin iterator in a class or module body answers as one in the body
# does: the methods a later reopening defines are not there yet.
class K
  def a = 1
  [1].each { p instance_methods(false).sort }
  {x: 1}.each { |k, v| p [k, method_defined?(:bq), public_method_defined?(:a)] }
  p 3.times.map { instance_methods(false).size }
  [1].each { [2].each { p private_instance_methods(false).sort } }
  [[1]].each { |(x)| p instance_methods(false).sort }
end
module M
  def mm = 1
  [1].each { p instance_methods(false).sort, method_defined?(:mq) }
end
class K
  def bq = 2
  private def pv = 3
  [1].each { p instance_methods(false).sort, private_instance_methods(false).sort }
end
module M
  def mq = 1
  [1].each { p instance_methods(false).sort, method_defined?(:mq) }
end
p K.instance_methods(false).sort, M.instance_methods(false).sort
