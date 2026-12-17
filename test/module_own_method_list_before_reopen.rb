# A module's own method list and method_defined? before a later reopening
# of the module answer as CRuby's do: the defs the reopening makes are not
# there yet, in the module's body and on the module's constant alike.
module M
  def a = 1
  p instance_methods(false).sort
  p method_defined?(:bq), public_method_defined?(:bq)
  def self.setup = (def mq = :m)
end
p M.instance_methods(false).sort
p M.method_defined?(:bq)
class K; include M; end
p K.new.respond_to?(:bq), K.method_defined?(:bq)

module M
  def bq = 2
  private def pz = 4
  p instance_methods(false).sort, private_instance_methods(false).sort
  setup
  p instance_methods(false).sort
end
p M.instance_methods(false).sort, M.public_instance_methods(false).sort
p M.method_defined?(:bq), K.new.respond_to?(:bq), K.new.bq
