module M
  class Base; end
end
class Base; end
class << M::Base
  def inherited(s); puts "M hook #{s}"; end
end
class C < Base; end
class Base
  def self.inherited(s); puts "top hook #{s}"; end
end
class E < Base; end
class F < M::Base; end
puts "done"
