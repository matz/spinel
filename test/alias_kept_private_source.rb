def keep(&block) = block

class K
  def self.foo = :old
  class << self
    undef foo
    $pending = keep { alias saved foo }
    private
    def foo = :new
  end
end

p $pending.call
begin
  p K.saved
rescue NoMethodError => e
  p e.name
end
p K.send(:saved)
