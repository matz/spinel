class String
  def self.fresh = :fresh
end
def keep(&block) = block
class K
  class << self
    def foo = :old
    undef foo
    $pending = keep { alias saved foo }
    def foo = :new
  end
end
p $pending.call
p K.saved
p K.respond_to?(:saved)
p String.fresh
