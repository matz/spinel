# a class statement on a builtin class inside another one reopens it
class Process::Status
  def twice = exitstatus.to_i * 2
end
system("exit 3")
p $?.twice, $?.class.equal?(Process::Status)
module Process
  class Tms
    def total = utime + stime >= 0
  end
end
p Process.times.total
class Thread::Mutex
  def held = synchronize { :held }
end
p Mutex.new.held, Thread::Mutex.equal?(Mutex)
class Thread
  class Queue
    def fill(*a) = a.each { |x| push(x) } && size
  end
end
p Queue.new.fill(1, 2)
class Errno::ENOENT
  def hint = "look elsewhere"
end
p((File.read("/nope/nope") rescue $!.hint))
class Enumerator::Lazy
  def firsts = first(2)
end
p [1, 2, 3].lazy.map { |x| x * 2 }.firsts
class Process::Status < Object; end
begin
  module Process
    module Status; end
  end
rescue TypeError => e
  puts e.message.lines.first
end
# a name that is no builtin class there is a new one
class File
  class Mine; def hi = :mine; end
end
class String::Status; def hi = :status; end
p File::Mine.new.hi, String::Status.new.hi
class Mine2 < File
  class Tms; def hi = :own; end
end
p Mine2::Tms.new.hi, Mine2::Tms.equal?(Process::Tms)
# the superclass of a class that is there is evaluated, once
class Process::Status < (puts "evaluated"; Object); end
class Twice; end
class Twice < (puts "again"; Object); end
class String < (puts "top"; Object); end
[-> { eval("class Process::Status < (raise 'stop'); end") }, -> { eval("class Process::Status < 5; end") }, -> { eval("class Twice < Kernel; end") }].each do |f|
  f.call
rescue TypeError, RuntimeError => e
  puts "#{e.class}: #{e.message}"
end
class Kid < Twice; def one = 1; end
class Kid < Twice; def two = 2; end
p Kid.new.one + Kid.new.two, Kid.superclass
