class Base
  module Process; WNOHANG = "base flag"; def self.who = "Base::Process"; end
  module GC; LIMIT = 1; end
  module Marshal; FMT = "b"; end
  module Math; PI2 = "base pi"; end
  module Signal; NAME = "base sig"; end
  module ObjectSpace; N = 10; end
  class File; def kind = "base file"; end
  class IO; def kind = "base io"; end
  class Time; def kind = "base time"; end
  Status = Struct.new(:code)
  Point = Data.define(:x)
end
class Own
  module Process; WNOHANG = "own flag"; def self.who = "Own::Process"; end
  module GC; LIMIT = 2; end
  module Marshal; FMT = "o"; end
  module Math; PI2 = "own pi"; end
  module Signal; NAME = "own sig"; end
  module ObjectSpace; N = 20; end
  class File; def kind = "own file"; end
  class IO; def kind = "own io"; end
  class Time; def kind = "own time"; end
  Status = Struct.new(:code, :msg)
  Point = Data.define(:x, :y)
  def self.v = [Process::WNOHANG, Process.who, GC::LIMIT, Marshal::FMT, Math::PI2, Signal::NAME, ObjectSpace::N]
  def self.objs = [File.new.kind, IO.new.kind, Time.new.kind, Status.new(1, "m").to_a, Point.new(x: 1, y: 2).y]
end
module Deep
  module Inner
    module Process; WNOHANG = "deep flag"; end
  end
end
p Own.v
p Own.objs
p [Base::Process::WNOHANG, Base::Process.who, Base::GC::LIMIT, Base::Marshal::FMT, Base::Math::PI2, Base::Signal::NAME, Base::ObjectSpace::N]
p [Base::File.new.kind, Base::IO.new.kind, Base::Time.new.kind, Base::Status.new(3).to_a, Base::Point.new(x: 4).x]
p Deep::Inner::Process::WNOHANG
p [Base::Process, Own::Process, Deep::Inner::Process, Base::File, Own::Time, Base::Status, Own::Point]
p Process::WNOHANG.is_a?(Integer)
p Math.sqrt(4.0)
p File.basename("/a/b.rb")
