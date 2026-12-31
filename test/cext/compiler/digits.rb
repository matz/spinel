require_relative "digits"

["7f1g", "7777", "0x1f", "", "zz-", "8", "Af09B", "é", "ffffffffffffffffffff"].each { |s| p Digits.scan(s) }
p Digits.bounded("123", 0), Digits.bounded("123", 2), Digits.bounded("12_3", 4)
p Digits.hexes
