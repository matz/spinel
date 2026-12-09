# Explicit send(:initialize) on a class whose lone conditional initialize
# did or did not run must dispatch through an absence-aware entry (BasicObject
# no-op / arity check or inherited super initialize), both alongside other
# initialize definitions and when it is the only one.
class Other
  def initialize
    @y = 2
  end
end

class KOff
  attr_reader :x
  if ARGV.size == 999
    def initialize
      @x = 1
    end
  end
end

class KOn
  attr_reader :x
  if ARGV.size == 0
    def initialize
      @x = 1
    end
  end
end

class KArgOff
  attr_reader :x
  if ARGV.size == 999
    def initialize(a)
      @x = a
    end
  end
end

class KArgOn
  attr_reader :x
  if ARGV.size == 0
    def initialize(a)
      @x = a
    end
  end
end

class Base
  attr_reader :b
  def initialize
    @b = 9
  end
end

class SubOff < Base
  attr_reader :s
  if ARGV.size == 999
    def initialize
      @s = 7
    end
  end
end

class SubOn < Base
  attr_reader :s
  if ARGV.size == 0
    def initialize
      @s = 7
    end
  end
end

keep = []

ko = KOff.allocate
keep << ko
ko.send(:initialize)
p [:off, ko.x]

kn = KOn.allocate
keep << kn
kn.send(:initialize)
p [:on, kn.x]

kao = KArgOff.allocate
keep << kao
kao.send(:initialize)
p [:arg_off_0, kao.x]

kao2 = KArgOff.allocate
keep << kao2
begin
  kao2.send(:initialize, 42)
  p [:arg_off_1_ok]
rescue ArgumentError => e
  p [:arg_off_1, e.class]
end

kan = KArgOn.allocate
keep << kan
begin
  kan.send(:initialize)
  p [:arg_on_0_ok]
rescue ArgumentError => e
  p [:arg_on_0, e.class]
end

kan2 = KArgOn.allocate
keep << kan2
kan2.send(:initialize, 42)
p [:arg_on_1, kan2.x]

so = SubOff.allocate
keep << so
so.send(:initialize)
p [:sub_off, so.b, so.s]

sn = SubOn.allocate
keep << sn
sn.send(:initialize)
p [:sub_on, sn.b, sn.s]

begin
  ko.public_send(:initialize)
  p [:pub_ok]
rescue NoMethodError => e
  p [:pub_err, e.class]
end
