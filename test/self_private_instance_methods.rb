# A class method lists its own class's private and protected methods, with
# the inherited ones: the list is a value, as the public one is.
class A
  def self.priv = private_instance_methods(true)
  def self.priv_all = private_instance_methods
  def self.priv_own = self.private_instance_methods(false)
  def self.prot = protected_instance_methods(true)
  def self.prot_all = self.protected_instance_methods
  def self.prot_own = protected_instance_methods(false)
  def self.kept
    list = private_instance_methods(true)
    list.select { |n| n.end_with?("hidden") }.size
  end
  class << self
    def inner = private_instance_methods(true)
  end
  def own = 1
  private def hidden = 2
  protected def shared = 3
end
class B < A
  private def b_hidden = 4
  protected def b_shared = 5
end
NAMES = %i[own hidden shared b_hidden b_shared puts]
def show(l) = puts("#{l}: #{yield.class} #{NAMES.select { |n| yield.include?(n) }.inspect}")
[A, B].each do |k|
  show("priv") { k.priv }
  show("priv_all") { k.priv_all }
  show("priv_own") { k.priv_own }
  show("prot") { k.prot }
  show("prot_all") { k.prot_all }
  show("prot_own") { k.prot_own }
  show("inner") { k.inner }
end
p A.kept, B.kept
