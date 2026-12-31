# $. is the line number of the last line a reader took (each_line,
# readline, foreach, and Kernel#gets, whose count is ARGF's); `$. = n` sets
# it. $@ is $!'s backtrace, nil outside a rescue. $< is ARGF. $> is $stdout
# under another name: a write of $> redirects puts, as a write of $stdout
# does.
require "tmpdir"
p $.
path = File.join(Dir.tmpdir, "sp_gvars_#{Process.pid}.txt")
File.write(path, "l1\nl2\nl3\n")
begin
  File.open(path) { |f| f.each_line { print $., " " }; puts }
  File.open(path) { |f| f.readline; f.readline; p $. }
  File.foreach(path) { print $., " " }
  puts
  File.open(path) { |f| f.gets; f.lineno = 7; f.gets; p $. }
ensure
  File.delete(path)
end
$. = 10
p $.
p $@
begin
  raise "x"
rescue => e
  p $@.equal?(e.backtrace), $@.class
end
p $@
p $<.class, $<.filename
p $>.equal?($stdout), $>.class
$> = $stderr
puts "to stderr"
$stdout = STDOUT
puts "to stdout"
p global_variables.include?(:$.), global_variables.include?(:$@), global_variables.include?(:$>)
