# A receiverless own method list or method_defined? in a class method, in
# a block or a lambda there, or in a lambda or proc of a class body,
# answers for the class the method is called on as CRuby does: the
# methods a later reopening defines are not there yet.
class J
  def a = 1
  def self.show = p(instance_methods(false).sort)
  def self.ks = p(self.instance_methods(false).sort)
  def self.has = p(method_defined?(:bq))
  def self.pv = p(private_instance_methods(false).sort)
  class << self
    def sc = p([name, instance_methods(false).sort, method_defined?(:bq, false)])
  end
  def self.each_show = [1].each { p instance_methods(false).sort }
  show; has; pv
  l = -> { p [instance_methods(false).sort, method_defined?(:bq, false)] }
  l.call
  L = l
  P = proc { p private_instance_methods(false) }
end
class JS < J
  def l1 = 1
end
J.show; JS.show; J.sc; JS.sc; J.ks; JS.ks; J.each_show; JS.each_show; J.has
J::L.call; J::P.call
class J
  def bq = 2
  private def pz = 3
end
class JS
  def l2 = 2
end
J.show; JS.show; J.sc; JS.sc; J.ks; JS.ks; J.each_show; JS.each_show; J.has; J.pv
J::L.call; J::P.call
module MM
  def x = 1
  def self.show = p(instance_methods(false).sort)
  show
end
module MM
  def y = 2
end
MM.show
