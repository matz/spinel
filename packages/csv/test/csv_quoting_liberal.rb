# CRuby's quoting rules: a quote only opens a field, and only a col_sep or a
# line end follows the closing one (else MalformedCSVError); liberal_parsing
# reads such quotes as text. CSV#readlines, and CSV.generate appending to the
# String it is handed.
require 'csv'
def try(s, **o)
  p CSV.parse(s, **o)
rescue CSV::MalformedCSVError => e
  puts "Malformed: #{e.message}"
end
try('"quoted" field')
try('a"b,c')
try("x,y\n\"q\"z,w")
try('"Johnson, Dwayne",Dwayne "The Rock" Johnson', liberal_parsing: true)
try('"quoted" field', liberal_parsing: true)
try('a"b,"c""d",e', liberal_parsing: true)
try('"a","b"' + "\r\n" + '"c",')
try(%q{"a""b",c})
c = CSV.new("a, b, c\nd, e, f")
p c.readlines
p CSV.new("", liberal_parsing: true).liberal_parsing?, CSV.new("").liberal_parsing?
str = +"x\n"
r = CSV.generate(str) { |csv| csv << [1, 2] }
p r.equal?(str), str
p CSV.generate { |csv| csv << [3] }
p CSV.parse_line('"a" b', liberal_parsing: true)
