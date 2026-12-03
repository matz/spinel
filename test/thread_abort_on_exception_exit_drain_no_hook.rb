# spinel: not-cruby -- CRuby ends a thread that has not run when main ends; Spinel's exit drain runs it, so its exception reaches main
# A thread with abort_on_exception whose first turn is the exit drain, in a
# program with no at_exit hook: its exception is main's uncaught exception,
# written to stderr, and the program ends with it.
Thread.report_on_exception = false
Thread.abort_on_exception = true
Thread.new { raise ArgumentError, "raised in the drain" }
puts "main done"
