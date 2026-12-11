# A thread block whose last statement reads a String element of a reader's
# `@x ||= {...}` answer: the compiler crashed emitting the receiver with no
# prelude buffer.
class Config
  def settings
    @settings ||= { "mode" => +"fast" }
  end
end

cfg = Config.new
t = Thread.new { cfg.settings["mode"] }
puts t.value

ts = 2.times.map { Thread.new { cfg.settings["mode"] } }
p ts.map(&:value)
ts[0].value << "!"
puts cfg.settings["mode"]
