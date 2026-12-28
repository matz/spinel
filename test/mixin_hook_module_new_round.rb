# A module includes one it makes itself with Module.new, which extends the module back, beside a hook that asks: the
# compiler asked each about the other without an end.
$log = []
module Low; end
module Round
  def self.prepended(base) = (base.class_eval { $log << include?(Low) }; $log << base.include?(Low))
  Back = Module.new {
    extend Round
  }
  def round = :round
  __send__(:include, Back)
end
class Rounded
  prepend Round
end
p Rounded.new.round, Round::Back.round, Rounded.include?(Round::Back), $log
