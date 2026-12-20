# spinel: reject-subclass: include of the builtin module IO::WaitReadable under a condition only the run time decides is not supported
# An include of a builtin module named by its path under a condition the
# run decides had no effect: `rescue IO::WaitReadable` missed the exception
# and is_a? answered false, where CRuby, the branch having run, rescues it
# and answers true: refused, as `include Comparable if c` is.
class Other < StandardError
  include IO::WaitReadable if ARGV.empty?
end
begin
  raise Other, "x"
rescue IO::WaitReadable
  puts "rescued"
rescue StandardError
  puts "missed"
end
p Other.new.is_a?(IO::WaitReadable)
