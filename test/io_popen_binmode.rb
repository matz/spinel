def read_mode(mode, **options)
  IO.popen(["printf", "abc"], mode, **options) do |io|
    p [io.binmode?, io.read.encoding.name]
  end
rescue ArgumentError => e
  puts e.message
end

read_mode("r", binmode: true)
read_mode("r", binmode: false)
read_mode("rb", binmode: nil)
read_mode("rb", binmode: false)
read_mode("rb", binmode: true)
read_mode("rt", binmode: false)
read_mode("r", textmode: true, binmode: true)
read_mode("rb", textmode: true)
read_mode("rb", textmode: nil)
read_mode("r", textmode: false, binmode: true)
read_mode("r", textmode: true, binmode: false)
read_mode("rt", textmode: false)
read_mode("rb", textmode: false)
read_mode("rb:UTF-8")
read_mode("r:UTF-8", binmode: true)
read_mode("r:BINARY")
read_mode("r:ASCII-8BIT")
