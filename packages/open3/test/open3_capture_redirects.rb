# The redirections that a caller gives to a capture, beside its own
require "open3"

$stdout.sync = true
# (the child writes to the stderr of the test for a value of :err)
$stderr.reopen(File::NULL)
KEYS = { "err" => :err, "2" => 2, "STDERR" => $stderr, "[err]" => [:err], "out" => :out, "1" => 1, "[out]" => [:out],
         "[out err]" => [:out, :err], "in" => :in, "0" => 0, "[1 2]" => [1, 2] }
VALUES = { ":out" => :out, "1" => 1, "STDOUT" => $stdout, ":err" => :err, "child out" => [:child, :out],
           "null" => "/dev/null", "close" => :close }
%i[capture2 capture2e capture3].each do |name|
  KEYS.each do |k, key|
    VALUES.each do |v, value|
      next if value == :close && key != :in
      r = begin
        case name
        when :capture2 then Open3.capture2("echo o; echo e >&2", key => value)[0]
        when :capture2e then Open3.capture2e("echo o; echo e >&2", key => value)[0]
        else Open3.capture3("echo o; echo e >&2", key => value).first(2)
        end
      rescue ArgumentError => e
        e.message
      end
      puts "#{name} #{k} => #{v}: #{r.inspect}"
    end
  end
end
p((Open3.capture2("echo hi", err: File::NULL, 2 => File::NULL) rescue $!.message))
# a capture leaves no descriptor open (Ruby can open a few of its own once)
highest = -> { IO.pipe.map { |io| io.fileno.tap { io.close } }.max }
Open3.capture2("true", err: 1)
before = highest.call
10.times { Open3.capture2("true", err: 1) }
p highest.call - before < 8
