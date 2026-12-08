# A signal that the process got as ignored: a trap answers "IGNORE" for it,
# and SIGINT does not raise Interrupt. The program ignores the signals and
# runs itself again as the child, which gets them as ignored.
require "rbconfig"

SIGNALS = %w[INT HUP TERM USR1 USR2 QUIT ALRM]

if ENV["TRAP_INHERITED_CHILD"]
  begin
    Process.kill("INT", Process.pid)
    sleep 0.1
    puts "INT stays ignored"
  rescue Interrupt
    puts "INT raised Interrupt"
  end
  SIGNALS.each { |s| puts "#{s}: #{trap(s, "DEFAULT").inspect}" }
else
  SIGNALS.each { |s| trap(s, "IGNORE") }
  p system({ "TRAP_INHERITED_CHILD" => "1" }, RbConfig.ruby, __FILE__)
end
