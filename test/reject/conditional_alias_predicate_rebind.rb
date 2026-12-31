# spinel: reject-unsupported: a conditional alias whose predicate may rebind the source method
class A
  def other = :new
  def self.choose
    alias_method :pick, :other
    true
  end

  def original = :old
  alias pick original
  alias saved pick if choose
end

p A.new.saved
