# A module nested in a class under an if the run decides is found by a
# scoped read in the class, when another class has a nested module of the
# same name.
class Base
  module Tools
    FLAG = "inherited flag"
    N = 1
  end
end
class Own
  if ARGV.empty? then module Tools
    FLAG = "private flag"
    N = 2
  end else Object.new end
  p Tools::FLAG
  def self.v
    Tools::FLAG
  end
  def self.n = Tools::N + 10
end
p Own.v
p Own.n
class Other
  if ARGV.empty?
    module Process
      WNOHANG = :mine
    end
  end
  def self.w = Process::WNOHANG
end
p Other.w
