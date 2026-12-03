# spinel: not-cruby -- CRuby ends the threads that have not run when main ends; Spinel's exit drain runs them, so the exception reaches main
# A thread with abort_on_exception whose first turn is the exit drain, beside
# a thread that yields in a loop and never ends, in a program with no at_exit
# hook: the drain stops for the exception, which is main's uncaught exception,
# written to stderr, and the program ends with it (status 1, which make
# thread-exit-status-test checks, at SPINEL_WORKERS=1 too).
Thread.report_on_exception = false
Thread.abort_on_exception = true
Thread.new { loop { Thread.pass } }
Thread.new { raise ArgumentError, "raised in the drain" }
puts "main done"
