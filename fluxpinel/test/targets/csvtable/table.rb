# A target program of make measure: prints a CSV file as a table, with the
# terminal-table gem (and the gems that it needs).

require "csv"
require "terminal-table"

rows = CSV.read(ARGV[0])
puts Terminal::Table.new(headings: rows.first, rows: rows.drop(1))
