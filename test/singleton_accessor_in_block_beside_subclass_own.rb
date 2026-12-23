# A class's singleton accessor declared in a block in `class << self`
# (`1.times do attr_accessor :zd end`) and a subclass's own singleton
# accessor of the same name read one class-level instance variable: a bare
# `zd` in the base's class method, run on the subclass, answers what the
# subclass's accessor wrote.

class Base
  class << self
    1.times do attr_accessor :zd end
  end
  def self.zone = zd
  def self.raw = @zd
end
class Own < Base
  class << self
    attr_accessor :zd
  end
end
Own.zd = "CET"
p Own.zone, Own.raw, Base.zone
Base.zd = "UTC"
p Base.zone, Own.zone, Own.zd

class Plain < Base; end
Plain.zd = "JST"
p Plain.zone, Plain.raw
