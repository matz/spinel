# Threads share the tables of forms already made.
ths = 8.times.map do |t|
  Thread.new do
    60.times.sum do |i|
      s = (0xac00 + t * 60 + i).chr("UTF-8")
      d = s.unicode_normalize(:nfd)
      d.size + (d.unicode_normalize(:nfc) == s ? 10 : 0) + (d.unicode_normalized?(:nfd) ? 100 : 0)
    end
  end
end
p ths.map(&:value)
