# A guard on the platform that is decided at compile time sets the match
# state when its frame reads it: `$~` after `RUBY_PLATFORM =~ /re/`, after
# `!~`, and after a regexp `when`, is what the match leaves, as the match
# runs in a frame that reads `$~`, `$&` or a group. A frame that reads none
# of them has its dead branch dropped as before; `match?` leaves the state.
require "rbconfig"

if RUBY_PLATFORM =~ /darwin|linux/
end
p $~.class, $&.nil?
if RUBY_PLATFORM !~ /mswin|mingw/
end
p $~
case RbConfig::CONFIG["host_os"]
when /darwin|linux/ then p :known
end
p Regexp.last_match.class

def frame_without_reads
  if RUBY_PLATFORM =~ /mswin|mingw/
    eval("1")
  end
  :decided
end
p frame_without_reads

"abc" =~ /b/
p(RUBY_PLATFORM.match?(/darwin|linux/))
p $&
