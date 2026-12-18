# A saved alias must not copy the class's own method when a prepended
# module can supply the method instead.
def keep(&block) = block
module Other
  def foo = :module
end
class K
  def self.foo = :old
  class << self
    undef foo
    $pending = keep { alias saved foo }
  end
end
def K.foo = :own
class << K
  prepend Other
end
$pending.call
p K.saved
