# `||=` of a name a module also declares as a class is read as before: the
# name stays on the top level's where the class statement does not run.
module Zed; end
module A
  if ARGV[0]
    class Zed; end
    Zed ||= Object
  end
  p Zed
end

module B
  if ARGV[0]
    class Zed; end
    Zed ||= raise("unused")
  end
  p Zed
end

module E
  if ARGV[0]
    class Zed; end
  end
  Zed ||= Object
  p Zed
  def self.read = Zed
end

module F
  if ARGV[0]
    class Zed; end
  end
  Zed ||= 5
  p Zed
end

p E.read
