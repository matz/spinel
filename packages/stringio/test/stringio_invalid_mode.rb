# A mode String that is none of CRuby's is ArgumentError, in StringIO.new,
# as mode: and in #reopen.
require "stringio"

%w[x q rw rbt rr ax +r R r+w bw r rb wb wx r+b rb+ a+ r:utf-8].push("").each do |m|
  row = [m]
  [-> { StringIO.new(+"abc", m) },
   -> { StringIO.new(+"abc", mode: m) },
   -> { StringIO.new.reopen(+"abc", m) }].each do |make|
    io = make.call
    row << [io.closed_read?, io.closed_write?, io.string]
  rescue ArgumentError => e
    row << e.message
  end
  p row
end
