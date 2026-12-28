# const_defined? with a name known at run time, on a builtin class or module
# that the program opens again (Process.pid does it to Process): it answered
# false for the constants of the builtin.
class File
  def self.twice(s) = s * 2
end

module Math
  GOLDEN = 1.618
end

module Outer
  module Process
    INNER = 1
  end

  def self.names(list) = list.map { |s| Process.const_defined?(s) }
end

p Process.pid == $$, File.twice("a")

def lim(args)
  map = { "n" => [:RLIMIT_NOFILE, 1], "z" => [:RLIMIT_ZORK, 1] }
  args.each do |a|
    sym, _ = map[a]
    next puts("#{a}: none") unless Process.const_defined?(sym)
    puts "#{a}: #{Process.getrlimit(Process.const_get(sym)).size}"
  end
end
lim(%w[n z])

%i[WNOHANG WUNTRACED CLOCK_REALTIME RLIM_INFINITY Status String Zork].each { |s| p [s, Process.const_defined?(s)] }
%w[SEPARATOR LOCK_EX Stat RDONLY Zork].each { |s| p [s, File.const_defined?(s)] }
%i[PI E GOLDEN DomainError Zork].each { |s| p [s, Math.const_defined?(s)] }

# a module of the program's with the name of a builtin one
p Outer.names(%i[INNER WNOHANG Zork])

# with the inherit flag: the program's own constants
%i[GOLDEN Zork].each { |s| p [s, Math.const_defined?(s, false), Math.const_defined?(s, true)] }
