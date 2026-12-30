require_relative "modebits"
["r", "rb", "r+", "w", "a", "ab+"].each do |mode|
  File.open(File::NULL, mode) do |file|
    p ModeBits.bits(file)
    file.sync = true
    p ModeBits.bits(file)
  end
end
IO.pipe do |r, w|
  p ModeBits.bits(r), ModeBits.bits(w)
  r.binmode
  p ModeBits.bits(r)
  w.close
  begin
    p ModeBits.bits(w)
  rescue IOError => e
    puts e.message
  end
end
