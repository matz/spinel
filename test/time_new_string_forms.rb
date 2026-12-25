# spinel: int64
# Time.new(string): precision:, a zone with seconds, a date with only a zone, and what each bad string raises
def e(n)
  t = yield
  puts "#{n}: #{t.inspect} #{t.utc_offset} #{t.subsec}"
rescue Exception => x
  puts "#{n}: #{x.class}: #{x.message}"
end
S = "2021-12-25 00:00:00.123456789876 +09:00"
e(1) { Time.new(S) }
e(2) { Time.new(S, precision: 3) }
e(3) { Time.new(S, precision: 12) }
e(4) { Time.new(S, precision: nil) }
e(5) { Time.new(S, precision: "") }
e(6) { Time.new(S, precision: 0) }
e(7) { Time.new("2021-12-25 00:00:00.98765", in: "+01:00", precision: 2) }
e(8) { Time.new("2021-12-25 00:00:00.5", precision: (puts("p"); 1), in: (puts("i"); "+01:00")) }
e(9) { [Time, 1][0].new("2021-12-25 00:00:00.98765 UTC", precision: 4) }
e(10) { Time.new("2020-12-25 00:57:47 +09:01:30") }
e(11) { Time.new("2020-12-25 00:57:47 +0900") }
e(12) { Time.new("2020-12-25 +09:00") }
e(13) { Time.new("2020-12 UTC") }
e(14) { Time.new("12020-01-02 03:04:05 K") }
e(15) { Time.new("-2020-01-02 03:04:05 -00:00") }
e(16) { Time.new("-220-01-02 03:04:05 Z") }
e(17) { Time.new("2020-01-01 00:00:00.123 UTC", precision: 9223372036854775808) }
e(19) { Time.new("0000000000000002020-01-01 UTC") }
["2020-12-25", "2020-12-25 00:56 +09:00", "2020-12-25 00:56. +0900", "2020-12-25 00. +0900", "2020-12-25 00:56:17. +0900",
 "2020-2-25 00:56:17 +0900", "2020-12-2 00:56:17 +0900", "2020-12-25 0:56:17 +0900", "2020-12-25 00:5:17 +0900",
 "2020-12-25 00:56:7 +0900", "2020-12-25 00:56:17 +23:61", "2020-12-25 00:56:17 +0960", "2020-12-25 00:56:17 UTC x",
 " 2020-12-25 00:56:17 UTC", "2020-12-25 00:56:17 UTC\n", "2020-17-25 00:56:17 UTC", "2020-12-32 00:56:17 UTC",
 "2020-12-25 00:56:17 UTC\0", "202-12-25 00:56:17", "-20-12-25 00:56:17",
 "2020-12 00:56:17", "2020-12-25 24:01:00 UTC", "2020-12-25 24:00:01 UTC", "x", ""].each { |s| e(s.inspect) { Time.new(s) } }
def k = (p yield) rescue p($!.class, $!.message)
k { Time.new("2020-01-01 00:00:00 UTC", precision: 2, bogus: 1) }
k { Time.new("2020-01-01 00:00:00", in: "+01:00", bogus: 1) }
k { Time.new("2020-01-01 00:00:00", bogus: 1) }
k { Time.new("2020-01-01 00:00:00.129", in: ("+" + "01:00"), precision: (GC.start; 2)) }
k { Time.new("2020-01-01 00:00:00.129", precision: (2 + ARGV.size), in: (GC.start; "+0" + "1:00")) }
k { Time.new("4294969316-01-01 00:00:00").year }
k { Time.new("4294969316-01-01 00:00:00 +09:00").year }
k { Time.new("292277000000-01-01 00:00:00 UTC").year }
begin
  t = Time.new("100000000000000000-01-01 UTC")
  puts t.year == 100000000000000000 ? "right or refused" : "wrong year"
rescue NotImplementedError
  puts "right or refused"
end
p Time.new("2020-01-01 00:00:00.55 UTC", precision: 1.0e19).nsec
