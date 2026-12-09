# logq LOG QUERY: load the log, then the query, and print each report.
#
# This file is the main of the project. The interpreter runs it, and the
# loops over the rows run in lib/logq.rb, which is native code. QUERY is a
# file of the user: the program reads it at each run.

require_relative "../lib/logq"
require_relative "../dsl"

abort "usage: logq LOG QUERY" unless ARGV.size == 2

n = Logq.load(ARGV[0])
puts "#{n} rows"
load ARGV[1]
REPORTS.run.each do |title, result|
  puts "== #{title}"
  case result
  when Array then result.each { |e| puts "  #{e}" }
  when Hash then result.each { |k, c| puts "  #{k}: #{c}" }
  else puts "  #{result}"
  end
end
