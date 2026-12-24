# The options of new, open and create that reach File.open: one it does not
# know is ignored. Each raised ArgumentError (unknown keyword).
require "tempfile"

p Tempfile.new("foo", textmode: true).class
p Tempfile.new("foo", crlf_newline: true).class
p Tempfile.new("foo", foo: 1).class
p Tempfile.new("foo", anonymous: true).path.nil?
p Tempfile.new("foo", external_encoding: "BINARY").external_encoding
p Tempfile.new("foo", encoding: "UTF-8").external_encoding
p Tempfile.new("foo", max_try: 0).class
p Tempfile.open("foo", foo: 1) { |t| t.class }
p Tempfile.open("foo", external_encoding: "BINARY") { |t| t.external_encoding }
p Tempfile.create("foo", foo: 1) { |t| t.class }
p Tempfile.create("foo", external_encoding: "BINARY") { |t| t.external_encoding }
p Tempfile.create("foo", max_try: 0) { |t| t.class }

# flags: joins the open flags
t = Tempfile.new("foo", flags: File::APPEND)
t.write("ab")
t.rewind
t.write("cd")
t.rewind
p t.read
Tempfile.create("foo", flags: File::APPEND) do |f|
  f.write("ab")
  f.rewind
  f.write("cd")
  f.rewind
  p f.read
end
