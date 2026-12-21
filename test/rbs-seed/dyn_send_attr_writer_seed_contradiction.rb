# A runtime-name send's arm that selects an attr writer stores its argument
# into the instance variable the --rbs pins. Where the argument contradicts
# that pin, the arm raises TypeError when the name selects it, as a def's
# arm does (dyn_send_arm_seed_contradiction.rb); the other arms run.
# spinel: rbs-seed-check
class DynWriterSeedWidget
  attr_accessor :label

  def initialize
    @label = "w"
  end

  def kind
    ARGV.size > 5 ? "other" : "gadget"
  end

  def check_gadget!(opts)
    opts[:force] ? "forced" : "plain"
  end

  def go
    send("check_#{kind}!".to_sym, force: true)
  end

  def set_by(name)
    send(name, force: true)
  end
end

w = DynWriterSeedWidget.new
p w.go
w.label = "x" + w.label
p w.label
begin
  w.set_by(ARGV.fetch(0, "label="))
  puts "not raised"
rescue TypeError => e
  puts "TypeError: #{e.message}"
end
p w.label
