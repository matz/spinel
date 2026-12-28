# Compiled code opens a builtin module again: GC and FileTest in
# test/kernel/app.rb, and Process, where spinel's own Ruby for Process.pid
# does. A script sees the module of the interpreter, with its functions and
# its constants. Only make test-host runs this file, and CRuby requires the
# kernel for its answer.

p FxKernel.pids == [Process.pid, Process.ppid], Process.pid == $$
p Process.const_defined?(:WNOHANG), Process::WNOHANG, Process.constants.include?(:CLOCK_MONOTONIC)
p Process::RLIMIT_NOFILE == Process.const_get("RLIMIT_NOFILE"), Process.getrlimit(:NOFILE).size
p Process.clock_gettime(Process::CLOCK_MONOTONIC).class
pid = fork { exit 3 }
p Process.wait2(pid)[1].exitstatus
p Process.class, Process.name

p GC.start, GC.stat.class
p FileTest.file?(__FILE__), FileTest.directory?(__FILE__)
p GC.class, FileTest.name

# the kernel's own methods of the module are beside them
p GC.kernel_mark, FileTest.kernel_mark, GC.respond_to?(:kernel_mark)
p FileTest.kernel_sum(1), FileTest.kernel_sum(1, 2)
p FileTest.method(:kernel_mark).call
