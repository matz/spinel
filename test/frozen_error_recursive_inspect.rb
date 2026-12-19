class FrozenInspection
  def initialize
    @count = 0
  end

  def inspect
    @count += 1
    "inspection"
  end

  def increment
    @count += 1
  end
end

object = FrozenInspection.new.freeze
2.times do
  begin
    object.increment
  rescue FrozenError => error
    p error.receiver.equal?(object)
  end
end
