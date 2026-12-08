# Tempfile's options as CRuby takes them: mode: flags ORed with
# RDWR|CREAT|EXCL (a String mode is a NoMethodError from `|`), encoding:
# passed to File.open, binmode:, anonymous: on create, the prefix/suffix
# checks, a "./" directory joined without a doubled slash, and the
# protected _close.
require "tempfile"

t = Tempfile.create(mode: File::RDONLY)
t.write("rw"); t.rewind
puts t.read
t.close
File.unlink(t.path)

begin
  Tempfile.create(mode: "wb")
rescue NoMethodError
  puts "NoMethodError for a String mode"
end

t = Tempfile.create(encoding: "ASCII-8BIT")
puts t.external_encoding
t.close
File.unlink(t.path)

t = Tempfile.new("enc", encoding: "ASCII-8BIT")
puts t.external_encoding
t.close!

Tempfile.open("enc", Dir.tmpdir, binmode: true) do |f|
  puts f.binmode?
  puts f.external_encoding
end

t = Tempfile.create(anonymous: true)
puts File.file?(t.path)
t.write("still here"); t.rewind
puts t.read
t.close

kept = nil
answer = Tempfile.create(anonymous: true) do |f|
  kept = f
  File.file?(f.path)
end
puts answer
puts kept.closed?

t = Tempfile.create(anonymous: false)
puts File.file?(t.path)
t.close
File.unlink(t.path)

[:sym, [:sym], ["ok", :suf], 9].each do |bad|
  begin
    Tempfile.create(bad)
  rescue ArgumentError => e
    puts e.message
  end
end

Tempfile.create(["a/b", "c/d"]) do |f|
  base = File.basename(f.path)
  puts base.start_with?("ab")
  puts base.end_with?("cd")
end

Tempfile.create("dot", "./") do |f|
  puts f.path.start_with?("./dot")
end

puts Tempfile.protected_instance_methods(false).include?(:_close)
t = Tempfile.new("c")
t.send(:_close)
puts t.closed?
puts File.file?(t.path)
t.unlink

# Tempfile#open reopens with the mode: flags and encoding: it was made with
t = Tempfile.new("ap", mode: File::APPEND)
t.write("A"); t.close
t.open
t.write("B"); t.close
puts File.read(t.path)
t.unlink
t = Tempfile.new("enc", encoding: "ASCII-8BIT")
t.close
t.open
puts t.external_encoding
t.close!
