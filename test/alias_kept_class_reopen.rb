def keep(&block) = block
class Class
  class << self
    def foo = :old
    undef foo
    $pending = keep { alias saved foo }
    begin
      $pending.call
    rescue NameError => e
      p e.name, e.message, e.receiver.equal?(Class.singleton_class)
    end
    def foo = :new
  end
end
p $pending.call
p Class.saved
