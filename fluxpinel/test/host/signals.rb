# Default SIGINT / SIGTERM and signal holding during set_backtrace in a host
# build (test/kernel/app.rb). Only make test-host runs this file.

begin
  begin
    Process.kill(:INT, Process.pid)
    sleep 0.5
    puts "not interrupted"
  ensure
    puts "ensure"
  end
rescue Interrupt => e
  p [e.class, e.signo, e.message]
end

begin
  Process.kill(:TERM, Process.pid)
  sleep 0.5
  puts "not terminated"
rescue SignalException => e
  p [e.class, e.signo, e.message]
end

# trap(:INT, "DEFAULT") restores the Interrupt raise
p trap(:INT, "IGNORE")
p trap(:INT, "DEFAULT")
begin
  Process.kill(:INT, Process.pid)
  sleep 0.5
  puts "not interrupted"
rescue Interrupt
  puts "default restored"
end

# Signals arriving during set_backtrace wait for the method to end and run
# before the raise completes, also with no sleep to hide races with the trap
# thread.
class Held < StandardError
  class << self; attr_accessor :act; end

  def set_backtrace(bt)
    Held.act.call
    puts "method ends"
    super
  end
end

def caught
  yield
rescue Exception => e
  e
end

trap(:USR1) { puts "trapped" }
5.times do
  Held.act = -> { Process.kill(:USR1, Process.pid) }
  p caught { raise Held }.class
end

# two signals that wait both run before the raise completes, in the order of
# their numbers, also beside a thread
trap(:USR2) { puts "trapped 2" }
2.times do |i|
  Thread.new { sleep } if i == 1
  20.times do
    Held.act = -> { Process.kill(:USR2, Process.pid); Process.kill(:USR1, Process.pid) }
    p caught { raise Held }.class
  end
end
trap(:USR1, "DEFAULT")
trap(:USR2, "DEFAULT")

5.times do
  Held.act = -> { Process.kill(:INT, Process.pid) }
  begin
    begin
      raise Held
    rescue Held
      puts "rescued"
    end
  rescue Interrupt
    puts "Interrupt"
  end
end
