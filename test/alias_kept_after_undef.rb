def keep(&block)
  block
end

class K
  NameError = RuntimeError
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
rescue ::NameError => e
  p e.message, e.name, e.receiver.equal?(K.singleton_class)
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
rescue ::NameError => e
  p e.message, e.name, e.receiver.equal?(K.singleton_class)
  p :missing
end
p K.saved

begin
  $pending.call
rescue ::NameError => e
  p e.message, e.name, e.receiver.equal?(K.singleton_class)
  p :too_late
end
p K.saved
