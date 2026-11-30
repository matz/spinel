# IO#external_encoding by open mode: binary for a "b" mode, nil for a
# handle that can write (w, a, +), the default external for a read-only one.
path = "/tmp/spinel_ee_modes_#{$$}.txt"
File.write(path, "abc\n")
%w[r r+ w w+ a a+ rb r+b wb ab w+b a+b].each do |m|
  File.open(path, m) { |f| puts "#{m}: #{f.external_encoding.inspect}" }
end
File.delete(path)
