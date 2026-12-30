# An operand that allocates beside a block built as a proc: the signal of trap, the Hash of ENV.update.
def mk(s) = s.dup
trap((mk("a"); "USR1")) { puts "got" }
Process.kill("USR1", Process.pid)
sleep 0.05
trap((mk("a"); :USR1), proc { puts "got2" })
Process.kill((mk("b"); "USR1"), (mk("c"); Process.pid))
sleep 0.05
h = proc { puts "got3" }
trap((mk("a"); mk("USR1")), h)
Process.kill("USR1", Process.pid)
sleep 0.05
p trap((mk("a"); "USR1"), mk("DEFAULT")) == h
ENV["SP_TEST_K"] = "1"
ENV.update({ mk("SP_TEST_K") => mk("2"), mk("SP_TEST_L") => mk("3") }) { |k, a, b| a + b }
p ENV["SP_TEST_K"], ENV["SP_TEST_L"]
