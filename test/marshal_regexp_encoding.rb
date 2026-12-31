# spinel: gc-stress
patterns = [/a/e, /b/is, /c/me, /d/s]
bytes = Marshal.dump(patterns)
p bytes
copy = Marshal.load(bytes)
p copy == patterns
copy.each { |re| p [re.encoding.name, re.options] }

reader, writer = IO.pipe
writer.write(bytes)
writer.close
p Marshal.load(reader) == patterns
reader.close

# Encoded source bytes which are invalid in UTF-8.
["\x04\bI/\a\xa4\xa2\x10\x06:\rencoding\"\vEUC-JP".b,
 "\x04\bI/\a\x82\xa0\x10\x06:\rencoding\"\x10Windows-31J".b].each do |dump|
  re = Marshal.load(dump)
  p re.encoding.name
  p Marshal.dump(re) == dump
end
