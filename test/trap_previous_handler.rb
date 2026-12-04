# trap returns "DEFAULT" as the previous handler of a signal Ruby handles
# itself (INT, HUP, QUIT, TERM, ALRM, USR1, USR2, CHLD), nil for PIPE and
# "SYSTEM_DEFAULT" for the others, before a trap and after trap(sig, "DEFAULT").
# The checks run in a spawned child, which starts with SIGPIPE at its default
# though the test runs with it ignored (a CI runner's): the first trap of a
# signal the process started with ignored answers "IGNORE".
if ENV["SP_TRAP_CHILD"]
  %w[INT HUP QUIT TERM ALRM USR1 USR2 CHLD WINCH TSTP URG PIPE].each do |s|
    first = trap(s) { }
    trap(s, "DEFAULT")
    puts "#{s} #{first.inspect} #{trap(s, "DEFAULT").inspect}"
  end
  $stdout.flush
  exit 0
end

cmd = RUBY_ENGINE == "spinel" ? [$0] : [ENV["RUBY"] || "ruby", $0]
Process.wait(Process.spawn({ "SP_TRAP_CHILD" => "1" }, *cmd))
p $?.success?
