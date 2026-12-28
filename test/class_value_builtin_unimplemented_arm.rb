# A call on a receiver that may be an object or a builtin class/module must
# compile when one of the receivers answers the method, even when a builtin's
# singleton method of the same name is not compiled by Spinel (e.g. Process.warmup,
# GC.config). A class that lacks the method raises NoMethodError only if reached.

class Sub
  def exit = true
  def warmup = true
  def config = 41
end

class Other; end

def leave(s)
  puts "left" if s.exit
end

# Reproducer A: Process has exit; Sub has exit.
leave(Sub.new)
leave(Process) if ARGV.length > 5

# Class without exit actually passed: NoMethodError at run time, rescued.
begin
  leave(Other)
rescue NoMethodError => e
  puts "exit_other:#{e.class}"
end

begin
  leave(String)
rescue NoMethodError => e
  puts "exit_string:#{e.class}"
end

# Process actually passed: calls Process.exit (SystemExit, rescued).
begin
  leave(Process)
rescue SystemExit => e
  puts "exit_process:#{e.status}"
end

# Another method name whose builtin class method is unimplemented (Process.warmup).
def check_warmup(s)
  puts "warm" if s.warmup
end

check_warmup(Sub.new)
check_warmup(Process) if ARGV.length > 5
begin
  check_warmup(Other)
rescue NoMethodError => e
  puts "warmup_other:#{e.class}"
end

# Statement position with an unimplemented builtin arm.
def run_stmt(s)
  s.warmup
  puts "after_stmt"
end

run_stmt(Sub.new)
run_stmt(Process) if ARGV.length > 5

# Non-boolean typed return beside an unimplemented builtin arm (GC.config).
def check_config(s)
  puts s.config + 1
end

check_config(Sub.new)
check_config(GC) if ARGV.length > 5
begin
  check_config(String)
rescue NoMethodError => e
  puts "config_string:#{e.class}"
end

# Class-typed receiver where a program module defines the class method beside GC.
module MyMod
  def self.config = 99
end

def check_cls(k)
  puts k.config
end

check_cls(MyMod)
check_cls(GC) if ARGV.length > 5
begin
  check_cls(Other)
rescue NoMethodError => e
  puts "cls_other:#{e.class}"
end

# Constant path prefix (Process::CLOCK_MONOTONIC) must not interfere.
_clk = Process::CLOCK_MONOTONIC
puts(_clk.is_a?(Integer) ? "clock_ok" : "clock_bad")

# The arguments run ahead of what the unsupported arm raises.
module Counted
  def self.config(_) = 99
end

def config_with(k)
  k.config((puts("arg"); {}))
rescue NotImplementedError
end

config_with(Counted)
config_with(GC)
