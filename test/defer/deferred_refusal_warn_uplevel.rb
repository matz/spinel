# Compiled with --defer-refusals: a program-defined warn method with the
# same keyword still dispatches normally, while a run-time Kernel#warn
# uplevel in a lambda stays refused and raises where it runs.
# spinel: defer-refusals: 1:ok
# spinel: defer-message: warn(uplevel:)
class Reporter
  def warn(message, uplevel:) = puts(message)
end

level = 1
Reporter.new.warn("ok", uplevel: level)
l = -> { Kernel.warn("deprecated", uplevel: level) }
l.call
