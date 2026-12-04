# spinel: not-cruby -- CRuby ends the threads that have not run when main ends; Spinel's exit drain runs them, so the exception reaches main
# A thread with abort_on_exception whose first turn is the exit drain, beside
# a thread that yields in a loop and never ends: the drain stops for the
# exception, raises it in main before the at_exit hooks, and $! in a hook is
# that exception. At SPINEL_WORKERS=1 the yielding thread kept the drain's
# loop running and the exception never fired (make thread-exit-status-test
# runs the same program without its hook there).
Thread.report_on_exception = false
Thread.abort_on_exception = true
at_exit { p [$!.class, $!.message]; exit!(0) }
Thread.new { loop { Thread.pass } }
Thread.new { raise ArgumentError, "raised in the drain" }
puts "main done"
