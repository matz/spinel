# A message reader in a reopened builtin exception: the exceptions of the
# other classes keep their text.
class IOError
  attr_reader :message, :code
end

class StandardError
  attr_reader :hint
end

class Mine < StandardError
  attr_reader :message

  def initialize(m) = @message = "mine #{m}"
end

[RuntimeError, Mine].each do |k|
  begin
    raise k, "x"
  rescue => e
    p e.message
    p e.hint
  end
end
