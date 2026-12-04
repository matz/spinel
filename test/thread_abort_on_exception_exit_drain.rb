# spinel: not-cruby -- CRuby ends a thread that has not run when main ends; Spinel's exit drain runs it, so its exception reaches main
# A thread with abort_on_exception whose first turn is the exit drain, after
# main's last statement. Its exception is raised in main there, before the
# at_exit hooks, as when the thread ends before main does, and $! in a hook is
# that exception. The second program has no hook: the exception is main's
# uncaught exception, and the program ends with it.
Thread.report_on_exception = false
Thread.abort_on_exception = true
at_exit { p [$!.class, $!.message]; exit!(0) }
Thread.new { raise ArgumentError, "raised in the drain" }
puts "main done"
