module Sandbox
  module Encoding
    UTF_8 = :name
    ASCII = :bad
  end
  def self.run(code)
    p code.chr(Encoding::UTF_8)
  rescue StandardError => e
    p e.class
  end
  def self.bad
    p [300, "z"].first.chr(Encoding::ASCII)
  rescue TypeError => e
    p e.message
  end
end

Sandbox.run(300)
class Symbol
  def to_str
    p self
    self == :bad ? 42 : "UTF-8"
  end
end
Sandbox.run(300)
Sandbox.run(-1)
Sandbox.run("z")
Sandbox.run(nil)
Sandbox.bad
class Symbol
  def to_str = "ASCII-8BIT"
end
Sandbox.run(300)
class Symbol
  undef_method :to_str
end
Sandbox.run(300)
