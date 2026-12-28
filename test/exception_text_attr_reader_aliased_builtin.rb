# A builtin exception reopened through another constant with a message
# reader: the other exceptions keep their text.
Wrong = ArgumentError
class Wrong
  attr_reader :message
end

class Mine < StandardError; end

class Kind < Wrong
  attr_reader :message

  def initialize(m) = @message = "kind #{m}"
end

begin
  raise "plain"
rescue => e
  p e.message
end
begin
  [].fetch(3)
rescue IndexError => e
  p e.message
end
[Mine, Kind].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
  end
end
