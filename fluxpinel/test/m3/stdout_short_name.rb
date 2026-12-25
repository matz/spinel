# $> is another name of $stdout
require "stringio"
o = $stdout
p $>.equal?($stdout), $>.class, defined?($>), defined?($stdout), global_variables.count(:$>), global_variables.count(:$stdout)
$> = StringIO.new
puts "a"
print "b"
$> << "c" << 1
$>.puts "d"
s = $>.string
q = $stdout.equal?($>)
$stdout = o
p s, q, $>.equal?(o)
alias $myout $>
p $myout.equal?($stdout)
$myout = StringIO.new
r = $stdout.class
$stdout = o
p r
$>&.puts "safe"
$> ||= 1
p $>.equal?(o)
printf($>, "%d\n", 3)
begin
  $> = 5
rescue TypeError => e
  p e.message
end
p $>.equal?(o)
p $*.equal?(ARGV), $*, $-0, $-F
$* << "x"
p ARGV
ARGV.clear
def swapped
  old = $>
  $> = StringIO.new
  yield
  $>.string
ensure
  $> = old
end
p swapped { puts 1; $stdout.puts 2 }, $stdout.equal?(o)
