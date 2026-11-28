# Each English name reads the special global it aliases: errinfo, the match
# globals, the separators, the process id and status. (The English names of
# the specials Spinel refuses to read today -- $@, $\, $., $>, $<, $* -- are
# refused the same way, at the read.)
require "English"

begin
  raise ArgumentError, "boom"
rescue
  p $ERROR_INFO.class, $ERROR_INFO.message
end
p $ERROR_INFO

if "hello world" =~ /o (w)or/
  p $MATCH, $PREMATCH, $POSTMATCH, $LAST_PAREN_MATCH
  p $LAST_MATCH_INFO.class, $LAST_MATCH_INFO[1]
end
"zzz" =~ /q/
p $MATCH, $LAST_MATCH_INFO

p $PID == Process.pid, $PROCESS_ID == $$
system("exit 3")
p $CHILD_STATUS.exitstatus
p $FS.inspect, $FIELD_SEPARATOR.inspect, $OFS.inspect, $OUTPUT_FIELD_SEPARATOR.inspect
p $RS, $INPUT_RECORD_SEPARATOR
puts "#{$ERROR_INFO.inspect} #$PID".start_with?("nil ")

# a class_eval String sees the program's aliases
class Probe
  class_eval "def self.pid_ok = $PID == Process.pid"
end
p Probe.pid_ok

# a later alias of the name to an ordinary global wins over a special one
$plain = 5
alias $pid_or_plain $$
alias $pid_or_plain $plain
p $pid_or_plain

# an alias in a branch that never runs does not alias
if false
  alias $never_aliased $!
end
begin
  raise "x"
rescue
  p $never_aliased
end
