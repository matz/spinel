# A send by a run-time name on a class value: an accessor of `class << self`,
# also one a class inherits, and one over a def of the superclass's (the table
# of SPINEL_DSEND=table answered NoMethodError for them)
class Base
  class << self
    attr_accessor :rank
    attr_reader :kind
    def set = @kind = :base
  end
end
class App < Base; end
def nm(s) = (ARGV[0] || s).to_sym
l = [Base, App, 3]
Base.set
Base.rank = 1
p l[0].send(nm("rank")), l[1].send(nm("rank"))
p l[1].send(nm("rank="), 5)
p l[1].rank, l[0].public_send(nm("rank")), l[0].send(nm("kind")), l[1].send(nm("kind"))
begin
  l[2].send(nm("rank"))
rescue NoMethodError => e
  puts e.message
end
begin
  l[0].send(nm("kind="), 1)
rescue NoMethodError => e
  puts e.message
end

class Plain
  def self.level_of = "def"
end
class Kept < Plain
  class << self
    attr_accessor :level_of
  end
end
Kept.level_of = 7
k = [Plain, Kept, 3]
p k[0].send(nm("level_of")), k[1].send(nm("level_of")), k[1].send(nm("level_of="), 8), k[1].level_of
