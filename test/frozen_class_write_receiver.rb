class Locked
  def self.change
    @mark = 1
  end
end
Locked.freeze
begin
  Locked.change
rescue FrozenError => e
  p e.receiver.equal?(Locked)
end
