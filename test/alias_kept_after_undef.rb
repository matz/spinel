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
begin
  $pending.call
rescue NameError
  p :too_early
end
def K.foo = :new
$pending.call
p K.saved

begin
  class << K
    undef foo
    alias missing foo
  end
rescue NameError
  p :missing
end
p K.saved

begin
  $pending.call
rescue NameError
  p :too_late
end
p K.saved
