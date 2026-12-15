# spinel: rbs-seed-run
# A respond_to? on an object names one of its seeded methods. The analysis
# types a probe call of that method (`recv.m(recv)`, never emitted) to
# answer it, and the seed check took the probe's dummy argument for a call
# that passes the receiver: `note: (Symbol) -> Symbol` was refused as
# contradicted.
class RespondProbe
  def note(event) = event
end
o = RespondProbe.new
p o.note(:a)
p o.respond_to?(:note)
p RespondProbe.new.respond_to?(:note)
