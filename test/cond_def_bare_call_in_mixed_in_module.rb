# A module method that calls a conditionally defined method by a bare name
# runs in the classes and modules that include or extend the module.

module Secret
  def shown = secret
  if ARGV.empty? then def secret = :s end
end

module Both
  include Secret
  extend self
end
p Both.shown

class Holder
  include Secret
end
p Holder.new.shown

class Deeper
  include Both
end
p Deeper.new.shown

module Hidden
  def told = kept
  if ARGV.empty? then private def kept = :h end
end
module Twice
  include Hidden
  extend self
end
p Twice.told

module Either
  def chosen = pick
  if ARGV.empty?
    def pick = :a
  else
    def pick = :b
  end
  extend self
end
class Chooser
  include Either
end
p Either.chosen, Chooser.new.chosen

module Absent
  def asked = missing
  if ARGV.size > 5 then def missing = :m end
end
module Lacks
  include Absent
  extend self
end
begin
  Lacks.asked
rescue NameError => e
  p e.class, e.name
end
class Lacking
  include Absent
end
begin
  Lacking.new.asked
rescue NameError => e
  p e.class, e.name
end
