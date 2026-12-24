$log = []
class Symbol
  def to_str
    $log << :to_str
    "ASCII-8BIT"
  end
end
module Sandbox
  module Encoding
    UTF_8 = :name
  end
  def self.run(n)
    s = n.chr(Encoding::UTF_8)
    p [s, s.encoding]
  end
end
Sandbox.run(200)
Sandbox.run([65, "z"].first)
