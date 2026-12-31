require_relative "packing"

big = 0x1234_5678_9abc_def0_1122
[0, 1, -1, 255, 256, -129, -255, -256, -257, -(2**63), -(2**64), -(2**64) - 1, -(2**80), -(2**80) + 1, -(2**80) - 1, big, -big].each do |value|
  [[0, 1, "l2"], [1, 1, "m"], [1, 1, "l2"], [1, 8, "Ln2"], [2, 5, "Lm"], [2, 6, "Ml2"], [16, 1, "Mm"]].each do |words, size, order|
    sign, bytes = Packing.pack(value, words, size, order)
    p [sign, bytes.unpack1("H*")]
  end
end
["", "M", "m", "MLm", "Mml"].each do |order|
  p Packing.pack(5, 2, 2, order)
rescue ArgumentError => e
  p e.message
end
