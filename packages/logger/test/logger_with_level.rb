# Logger#sev_threshold / #sev_threshold= are #level / #level=; #with_level
# runs a block at another level and puts the level back, also on a raise.
require "logger"
require "stringio"

io = StringIO.new
log = Logger.new(io)
log.formatter = proc { |sev, _t, _p, msg| "#{sev}: #{msg}\n" }
log.sev_threshold = Logger::WARN
p log.level, log.sev_threshold
log.info("hidden")
r = log.with_level(:debug) do
  log.debug("shown inside")
  :done
end
p r, log.level
log.debug("hidden again")
begin
  log.with_level(Logger::ERROR) { raise "boom" }
rescue RuntimeError
end
p log.level
print io.string

# the override is the current Fiber's: another thread sees the logger's level
log2 = Logger.new(nil)
log2.level = :warn
seen = nil
log2.with_level(:debug) do
  seen = Thread.new { log2.level }.value
  p log2.level
end
p seen, log2.debug?
