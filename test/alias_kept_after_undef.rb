def keep(&block)
  block
end

class K
  def self.foo = :old
  class << self
    undef foo
    $pending = keep do
      alias saved foo
      p :completed
    end
  end
end
def K.foo = :new
$pending.call

begin
  class << K
    undef foo
    alias missing foo
  end
rescue NameError
  p :missing
end
