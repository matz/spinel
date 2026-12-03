class Base
  module Process
    WNOHANG = "inherited flag"
  end
end

class Own
  module Process
    WNOHANG = "private flag"
  end

  def self.v
    Process::WNOHANG
  end
end

class Alpha
  module Enumerable
    TAG = "alpha-enum"
  end
  def self.tag
    Enumerable::TAG
  end
end

class Beta
  module Enumerable
    TAG = "beta-enum"
  end
  def self.tag
    Enumerable::TAG
  end
end

p Base::Process::WNOHANG
p Own::Process::WNOHANG
p Own.v
p Base::Process.name
p Own::Process.name
p ::Process.pid > 0
p Alpha.tag
p Beta.tag
p Alpha::Enumerable.name
p Beta::Enumerable.name
